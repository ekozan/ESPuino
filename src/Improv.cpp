#include <Arduino.h>
#include "settings.h"

#include "Improv.h"

#include "Log.h"
#include "System.h"
#include "Wlan.h"
#include "gitrevision.h"

#include <WiFi.h>
#include <vector>

// ---------------------------------------------------------------------------------------------
// Protocol constants (Improv Wi-Fi v1)
// ---------------------------------------------------------------------------------------------
namespace {

enum ImprovState : uint8_t {
	StateAuthorized = 0x02, // "ready"
	StateProvisioning = 0x03,
	StateProvisioned = 0x04,
};

enum ImprovError : uint8_t {
	ErrorNone = 0x00,
	ErrorInvalidRpc = 0x01,
	ErrorUnknownRpc = 0x02,
	ErrorUnableToConnect = 0x03,
	ErrorUnknown = 0xFF,
};

enum ImprovCommand : uint8_t {
	CmdWifiSettings = 0x01,
	CmdRequestState = 0x02,
	CmdDeviceInfo = 0x03,
	CmdScanNetworks = 0x04,
};

enum SerialType : uint8_t {
	TypeState = 0x01,
	TypeError = 0x02,
	TypeRpc = 0x03,
	TypeRpcResult = 0x04,
};

constexpr uint32_t ProvisionTimeoutMs = 30000;

// ---------------------------------------------------------------------------------------------
// State (loop() only)
// ---------------------------------------------------------------------------------------------
bool provisioning = false;
String provisioningSsid;
uint32_t provisioningStart = 0;

// Serial parser
std::vector<uint8_t> serialBuffer;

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
	if (provisioning) {
		return StateProvisioning;
	}
	return Wlan_IsConnected() ? StateProvisioned : StateAuthorized;
}

void startProvisioning(const WiFiSettings &settings) {
	Log_Printf(LOGLEVEL_NOTICE, "Improv: WiFi '%s' received, connecting", settings.ssid.c_str());
	if (!Wlan_ProvisionNetwork(settings)) {
		serialSendError(ErrorUnknown);
		return;
	}
	provisioning = true;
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
			startProvisioning(settings);
			serialSendState(serialCurrentState());
			break;
		}
		case CmdRequestState:
			serialSendState(serialCurrentState());
			if (Wlan_IsConnected()) {
				serialSend(TypeRpcResult, buildRpcResult(CmdRequestState, {deviceUrl()}));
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

void provisioningCyclic() {
	if (!provisioning) {
		return;
	}
	if (connectedTo(provisioningSsid)) {
		provisioning = false;
		Log_Printf(LOGLEVEL_NOTICE, "Improv: connected, %s", deviceUrl().c_str());
		serialSendState(StateProvisioned);
		serialSend(TypeRpcResult, buildRpcResult(CmdWifiSettings, {deviceUrl()}));
		System_IndicateOk();
	} else if (millis() - provisioningStart > ProvisionTimeoutMs) {
		provisioning = false;
		Log_Printf(LOGLEVEL_ERROR, "Improv: could not join '%s'", provisioningSsid.c_str());
		serialSendError(ErrorUnableToConnect);
		serialSendState(StateAuthorized);
		System_IndicateError();
	}
}

} // namespace

void Improv_Cyclic(void) {
	serialPoll();
	provisioningCyclic();
}
