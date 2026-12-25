#include <Arduino.h>
#include "settings.h"

#include "Improv.h"

#include "AudioPlayer.h"
#include "Log.h"
#include "System.h"
#include "Wlan.h"
#include "gitrevision.h"

// Improv BLE needs a BLE host: NimBLE on the S3 (sdkconfig.defaults.esp32s3). The classic ESP32
// builds only enable Classic Bluetooth for A2DP, so they get Improv Serial only.
#if defined(CONFIG_BT_NIMBLE_ENABLED) || defined(CONFIG_BT_BLE_ENABLED)
	#define IMPROV_BLE_SUPPORTED
	#include <BLEDevice.h>
	#include <BLEServer.h>
#endif

#ifdef IMPROV_BLE_SUPPORTED
// The Arduino core releases the Bluetooth controller memory at boot unless a library claims it:
// keep it, Improv BLE may start later (no known WiFi, button combination). It is released for good
// by BLEDevice::deinit(true) once the Bluetooth setup is over.
extern "C" bool bleInUse(void) {
	return true;
}
#endif
#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <vector>

// ---------------------------------------------------------------------------------------------
// Protocol constants (Improv Wi-Fi v1)
// ---------------------------------------------------------------------------------------------
namespace {

enum ImprovState : uint8_t {
	StateStopped = 0x00,
	StateAuthRequired = 0x01, // BLE only
	StateAuthorized = 0x02, // "ready" over serial
	StateProvisioning = 0x03,
	StateProvisioned = 0x04,
};

enum ImprovError : uint8_t {
	ErrorNone = 0x00,
	ErrorInvalidRpc = 0x01,
	ErrorUnknownRpc = 0x02,
	ErrorUnableToConnect = 0x03,
	ErrorNotAuthorized = 0x04,
	ErrorUnknown = 0xFF,
};

enum ImprovCommand : uint8_t {
	CmdWifiSettings = 0x01,
	CmdIdentifyOrState = 0x02, // BLE: identify, serial: request current state
	CmdDeviceInfo = 0x03,
	CmdScanNetworks = 0x04,
};

enum SerialType : uint8_t {
	TypeState = 0x01,
	TypeError = 0x02,
	TypeRpc = 0x03,
	TypeRpcResult = 0x04,
};

enum class Channel : uint8_t {
	None,
	Serial,
	Ble
};

constexpr uint32_t ProvisionTimeoutMs = 30000;
constexpr uint32_t AuthorizedDurationMs = 60000;
constexpr uint32_t BleWindowMs = 5 * 60000; // BLE switched off after this without a client
constexpr uint32_t BleLingerAfterSuccessMs = 15000; // lets the client read the URL

const char *ServiceUuid = "00467768-6228-2272-4663-277478268000";
const char *StateUuid = "00467768-6228-2272-4663-277478268001";
const char *ErrorUuid = "00467768-6228-2272-4663-277478268002";
const char *RpcCommandUuid = "00467768-6228-2272-4663-277478268003";
const char *RpcResultUuid = "00467768-6228-2272-4663-277478268004";
const char *CapabilitiesUuid = "00467768-6228-2272-4663-277478268005";

// ---------------------------------------------------------------------------------------------
// State shared by both channels (loop() only, except the BLE inbox)
// ---------------------------------------------------------------------------------------------
Channel provisioningChannel = Channel::None;
String provisioningSsid;
uint32_t provisioningStart = 0;

// Serial parser
std::vector<uint8_t> serialBuffer;

#ifdef IMPROV_BLE_SUPPORTED
// BLE
bool bleRunning = false;
bool bleReleased = false; // BLEDevice::deinit(true) frees the controller memory for good
ImprovState bleState = StateStopped;
uint32_t bleStartedAt = 0;
volatile bool bleClientConnected = false;
volatile bool bleAuthorizeRequest = false;
BLEServer *bleServer = nullptr;
BLECharacteristic *bleStateChar = nullptr;
BLECharacteristic *bleErrorChar = nullptr;
BLECharacteristic *bleRpcResultChar = nullptr;

// Written by the NimBLE host task, consumed by loop()
SemaphoreHandle_t bleInboxMutex = nullptr;
std::vector<uint8_t> bleInbox;
volatile bool bleInboxFull = false;

#endif
uint32_t bleAuthorizedAt = 0;
uint32_t bleProvisionedAt = 0;

uint8_t checksum(const uint8_t *data, size_t len) {
	uint8_t sum = 0;
	for (size_t i = 0; i < len; i++) {
		sum += data[i];
	}
	return sum;
}

String deviceUrl() {
	return "http://" + Wlan_GetIpAddress() + "/";
}

bool connectedTo(const String &ssid) {
	return Wlan_IsConnected() && WiFi.SSID() == ssid;
}

// Strings are length-prefixed: [command, total length, len1, str1, len2, str2, ...]
std::vector<uint8_t> buildRpcResult(uint8_t command, const std::vector<String> &strings) {
	std::vector<uint8_t> out {command, 0};
	for (const String &s : strings) {
		const size_t len = std::min<size_t>(s.length(), 255);
		out.push_back(static_cast<uint8_t>(len));
		out.insert(out.end(), s.c_str(), s.c_str() + len);
	}
	out[1] = static_cast<uint8_t>(out.size() - 2);
	return out;
}

// Parses [ssid length, ssid, password length, password]
bool parseWifiSettings(const uint8_t *data, size_t len, WiFiSettings &settings) {
	if (len < 2) {
		return false;
	}
	const size_t ssidLen = data[0];
	if (ssidLen == 0 || ssidLen + 2u > len) {
		return false;
	}
	const size_t passLen = data[1 + ssidLen];
	if (2 + ssidLen + passLen > len) {
		return false;
	}
	settings.ssid = String(reinterpret_cast<const char *>(data + 1), ssidLen);
	settings.password = String(reinterpret_cast<const char *>(data + 2 + ssidLen), passLen);
	return settings.isValid();
}

// ---------------------------------------------------------------------------------------------
// Serial channel
// ---------------------------------------------------------------------------------------------
void serialSend(SerialType type, const std::vector<uint8_t> &data) {
	std::vector<uint8_t> packet {'I', 'M', 'P', 'R', 'O', 'V', 0x01, type, static_cast<uint8_t>(data.size())};
	packet.insert(packet.end(), data.begin(), data.end());
	packet.push_back(checksum(packet.data(), packet.size()));
	packet.push_back('\n');
	Serial.write(packet.data(), packet.size());
	Serial.flush();
}

void serialSendState(ImprovState state) {
	serialSend(TypeState, {state});
}

void serialSendError(ImprovError error) {
	serialSend(TypeError, {error});
}

ImprovState serialCurrentState() {
	if (provisioningChannel == Channel::Serial) {
		return StateProvisioning;
	}
	return Wlan_IsConnected() ? StateProvisioned : StateAuthorized;
}

void startProvisioning(Channel channel, const WiFiSettings &settings) {
	Log_Printf(LOGLEVEL_NOTICE, "Improv: WiFi '%s' received, connecting", settings.ssid.c_str());
	if (!Wlan_ProvisionNetwork(settings)) {
		if (channel == Channel::Serial) {
			serialSendError(ErrorUnknown);
		}
		return;
	}
	provisioningChannel = channel;
	provisioningSsid = settings.ssid;
	provisioningStart = millis();
}

void serialHandleRpc(const uint8_t *data, size_t len) {
	if (len < 2 || data[1] + 2u > len) {
		serialSendError(ErrorInvalidRpc);
		return;
	}
	const uint8_t command = data[0];
	const uint8_t *payload = data + 2;
	const size_t payloadLen = data[1];

	switch (command) {
		case CmdWifiSettings: {
			WiFiSettings settings;
			if (!parseWifiSettings(payload, payloadLen, settings)) {
				serialSendError(ErrorInvalidRpc);
				return;
			}
			serialSendError(ErrorNone);
			startProvisioning(Channel::Serial, settings);
			serialSendState(serialCurrentState());
			break;
		}
		case CmdIdentifyOrState:
			serialSendState(serialCurrentState());
			if (Wlan_IsConnected()) {
				serialSend(TypeRpcResult, buildRpcResult(CmdIdentifyOrState, {deviceUrl()}));
			}
			break;
		case CmdDeviceInfo:
			serialSend(TypeRpcResult, buildRpcResult(CmdDeviceInfo, {"ESPuino", softwareRevisionShort, "ESP32-S3", Wlan_GetHostname()}));
			break;
		case CmdScanNetworks: {
			const int16_t found = WiFi.scanNetworks(false, false);
			for (int16_t i = 0; i < found; i++) {
				const String ssid = WiFi.SSID(i);
				if (ssid.isEmpty()) {
					continue;
				}
				serialSend(TypeRpcResult, buildRpcResult(CmdScanNetworks, {ssid, String(WiFi.RSSI(i)), WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "NO" : "YES"}));
			}
			WiFi.scanDelete();
			serialSend(TypeRpcResult, buildRpcResult(CmdScanNetworks, {}));
			break;
		}
		default:
			serialSendError(ErrorUnknownRpc);
			break;
	}
}

// Bytes that are not an Improv packet (someone typing in a terminal) are simply dropped.
void serialPoll() {
	static const uint8_t header[] = {'I', 'M', 'P', 'R', 'O', 'V'};
	while (Serial.available() > 0) {
		const int c = Serial.read();
		if (c < 0) {
			break;
		}
		const uint8_t byte = static_cast<uint8_t>(c);
		const size_t pos = serialBuffer.size();
		if (pos < sizeof(header)) {
			if (byte != header[pos]) {
				serialBuffer.clear();
				if (byte == header[0]) {
					serialBuffer.push_back(byte);
				}
			} else {
				serialBuffer.push_back(byte);
			}
			continue;
		}
		serialBuffer.push_back(byte);
		if (serialBuffer.size() < 9) {
			continue; // version, type, length still to come
		}
		const size_t total = 9u + serialBuffer[8] + 1u;
		if (serialBuffer.size() < total) {
			continue;
		}
		const bool valid = serialBuffer[6] == 0x01 && checksum(serialBuffer.data(), total - 1) == serialBuffer[total - 1];
		if (valid && serialBuffer[7] == TypeRpc) {
			serialHandleRpc(serialBuffer.data() + 9, serialBuffer[8]);
		} else if (!valid) {
			serialSendError(ErrorInvalidRpc);
		}
		serialBuffer.clear();
	}
}

#ifdef IMPROV_BLE_SUPPORTED
// ---------------------------------------------------------------------------------------------
// BLE channel
// ---------------------------------------------------------------------------------------------
void bleSetState(ImprovState state) {
	bleState = state;
	if (bleStateChar != nullptr) {
		uint8_t value = state;
		bleStateChar->setValue(&value, 1);
		bleStateChar->notify();
	}
}

void bleSetError(ImprovError error) {
	if (bleErrorChar != nullptr) {
		uint8_t value = error;
		bleErrorChar->setValue(&value, 1);
		bleErrorChar->notify();
	}
}

void bleSendResult(uint8_t command, const std::vector<String> &strings) {
	if (bleRpcResultChar == nullptr) {
		return;
	}
	std::vector<uint8_t> out = buildRpcResult(command, strings);
	out.push_back(checksum(out.data(), out.size()));
	bleRpcResultChar->setValue(out.data(), out.size());
	bleRpcResultChar->notify();
}

class ServerCallbacks : public BLEServerCallbacks {
	void onConnect(BLEServer *) override {
		bleClientConnected = true;
	}
	void onDisconnect(BLEServer *server) override {
		bleClientConnected = false;
		server->startAdvertising(); // stay discoverable for another try
	}
};

class RpcCallbacks : public BLECharacteristicCallbacks {
	void onWrite(BLECharacteristic *characteristic) override {
		String value = characteristic->getValue();
		if (bleInboxMutex == nullptr || value.length() == 0) {
			return;
		}
		xSemaphoreTake(bleInboxMutex, portMAX_DELAY);
		bleInbox.assign(value.c_str(), value.c_str() + value.length());
		bleInboxFull = true;
		xSemaphoreGive(bleInboxMutex);
	}
};

void bleStop() {
	if (!bleRunning) {
		return;
	}
	Log_Println("Improv: Bluetooth off", LOGLEVEL_NOTICE);
	bleRunning = false;
	bleStateChar = bleErrorChar = bleRpcResultChar = nullptr;
	bleServer = nullptr;
	BLEDevice::deinit(true); // gives the controller memory back to WiFi and audio
	bleReleased = true;
	bleState = StateStopped;
}

void bleHandleRpc(const std::vector<uint8_t> &data) {
	if (data.size() < 3 || data[1] + 3u > data.size() || checksum(data.data(), data[1] + 2u) != data[data[1] + 2u]) {
		bleSetError(ErrorInvalidRpc);
		return;
	}
	const uint8_t command = data[0];
	switch (command) {
		case CmdWifiSettings: {
			if (bleState != StateAuthorized) {
				bleSetError(ErrorNotAuthorized);
				return;
			}
			WiFiSettings settings;
			if (!parseWifiSettings(data.data() + 2, data[1], settings)) {
				bleSetError(ErrorInvalidRpc);
				return;
			}
			bleSetError(ErrorNone);
			bleSetState(StateProvisioning);
			startProvisioning(Channel::Ble, settings);
			if (provisioningChannel != Channel::Ble) {
				bleSetState(StateAuthorized);
				bleSetError(ErrorUnknown);
			}
			break;
		}
		case CmdIdentifyOrState:
			bleSetError(ErrorNone);
#ifdef JINGLE_STARTUP
			AudioPlayer_RequestJingle(JINGLE_STARTUP); // "here I am"
#endif
			break;
		default:
			bleSetError(ErrorUnknownRpc);
			break;
	}
}

void bleStart(bool authorized) {
	if (bleRunning) {
		if (authorized && bleState == StateAuthRequired) {
			Improv_Authorize();
		}
		return;
	}
	if (bleReleased) {
		Log_Println("Improv: Bluetooth was already used since boot, restart the box to use it again", LOGLEVEL_ERROR);
		System_IndicateError();
		return;
	}
	if (bleInboxMutex == nullptr) {
		bleInboxMutex = xSemaphoreCreateMutex();
	}

	String name = Wlan_GetHostname();
	if (name.isEmpty()) {
		name = "ESPuino";
	}
	if (!BLEDevice::init(name)) {
		Log_Println("Improv: Bluetooth could not be started", LOGLEVEL_ERROR);
		return;
	}
	bleServer = BLEDevice::createServer();
	bleServer->setCallbacks(new ServerCallbacks());
	BLEService *service = bleServer->createService(ServiceUuid);

	bleStateChar = service->createCharacteristic(StateUuid, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
	bleErrorChar = service->createCharacteristic(ErrorUuid, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
	BLECharacteristic *rpc = service->createCharacteristic(RpcCommandUuid, BLECharacteristic::PROPERTY_WRITE);
	rpc->setCallbacks(new RpcCallbacks());
	bleRpcResultChar = service->createCharacteristic(RpcResultUuid, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
	BLECharacteristic *capabilities = service->createCharacteristic(CapabilitiesUuid, BLECharacteristic::PROPERTY_READ);
	uint8_t caps = 0x01; // identify: plays the startup jingle
	capabilities->setValue(&caps, 1);
	uint8_t none = ErrorNone;
	bleErrorChar->setValue(&none, 1);
	service->start();

	BLEAdvertising *advertising = BLEDevice::getAdvertising();
	advertising->addServiceUUID(ServiceUuid);
	advertising->setScanResponse(true);
	BLEDevice::startAdvertising();

	bleRunning = true;
	bleStartedAt = millis();
	bleProvisionedAt = 0;
	bleSetState(authorized ? StateAuthorized : StateAuthRequired);
	bleAuthorizedAt = millis();
	Log_Printf(LOGLEVEL_NOTICE, "Improv: Bluetooth setup on as '%s' (%s)", name.c_str(), authorized ? "authorized" : "press Play to authorize");
#ifdef JINGLE_STARTUP
	AudioPlayer_RequestJingle(JINGLE_STARTUP);
#endif
}

void bleCyclic() {
	// Automatic start: the box could not join any known WiFi and opened its setup access point
	static bool autoStarted = false;
	if (!autoStarted && !bleRunning && !bleReleased && strcmp(Wlan_GetConnectState(), "ap") == 0) {
		autoStarted = true;
		bleStart(false);
	}
	if (!bleRunning) {
		return;
	}

	if (bleAuthorizeRequest) {
		bleAuthorizeRequest = false;
		if (bleState == StateAuthRequired || bleState == StateAuthorized) {
			bleAuthorizedAt = millis();
			if (bleState == StateAuthRequired) {
				Log_Println("Improv: authorized", LOGLEVEL_NOTICE);
				bleSetState(StateAuthorized);
			}
		}
	}

	if (bleInboxFull) {
		std::vector<uint8_t> data;
		xSemaphoreTake(bleInboxMutex, portMAX_DELAY);
		data.swap(bleInbox);
		bleInboxFull = false;
		xSemaphoreGive(bleInboxMutex);
		bleHandleRpc(data);
	}

	if (bleState == StateAuthorized && millis() - bleAuthorizedAt > AuthorizedDurationMs) {
		bleSetState(StateAuthRequired);
	}
	if (bleProvisionedAt != 0 && millis() - bleProvisionedAt > BleLingerAfterSuccessMs) {
		bleStop();
		return;
	}
	if (!bleClientConnected && bleState != StateProvisioning && millis() - bleStartedAt > BleWindowMs) {
		bleStop();
	}
}

#else
bool bleRunning = false;
void bleSetState(ImprovState) { }
void bleSetError(ImprovError) { }
void bleSendResult(uint8_t, const std::vector<String> &) { }
void bleStart(bool) {
	Log_Println("Improv: no Bluetooth LE in this build", LOGLEVEL_ERROR);
}
void bleCyclic() { }
#endif

void provisioningCyclic() {
	if (provisioningChannel == Channel::None) {
		return;
	}
	const Channel channel = provisioningChannel;
	if (connectedTo(provisioningSsid)) {
		provisioningChannel = Channel::None;
		Log_Printf(LOGLEVEL_NOTICE, "Improv: connected, %s", deviceUrl().c_str());
		if (channel == Channel::Serial) {
			serialSendState(StateProvisioned);
			serialSend(TypeRpcResult, buildRpcResult(CmdWifiSettings, {deviceUrl()}));
		} else if (bleRunning) {
			bleSetState(StateProvisioned);
			bleSendResult(CmdWifiSettings, {deviceUrl()});
			bleProvisionedAt = millis();
		}
		System_IndicateOk();
	} else if (millis() - provisioningStart > ProvisionTimeoutMs) {
		provisioningChannel = Channel::None;
		Log_Printf(LOGLEVEL_ERROR, "Improv: could not join '%s'", provisioningSsid.c_str());
		if (channel == Channel::Serial) {
			serialSendError(ErrorUnableToConnect);
			serialSendState(StateAuthorized);
		} else if (bleRunning) {
			bleSetError(ErrorUnableToConnect);
			bleSetState(StateAuthorized);
			bleAuthorizedAt = millis(); // let them retype the password without pressing Play again
		}
		System_IndicateError();
	}
}

} // namespace

void Improv_Cyclic(void) {
	serialPoll();
	provisioningCyclic();
	bleCyclic();
}

void Improv_StartBle(bool authorized) {
	bleStart(authorized);
}

void Improv_Authorize(void) {
#ifdef IMPROV_BLE_SUPPORTED
	bleAuthorizeRequest = true;
#endif
}
