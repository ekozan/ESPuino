#pragma once

// Improv Wi-Fi (https://www.improv-wifi.com): sets the box's WiFi from a browser or an app.
//  - over USB (Improv Serial): always on, used by the web installer right after flashing;
//  - over Bluetooth Low Energy (Improv BLE): only for a few minutes, when the box cannot reach any
//    known WiFi (setup access point) or on a button combination. A press on Play authorizes it.
void Improv_Cyclic(void); // from loop()
void Improv_StartBle(bool authorized); // button combination: authorized right away
void Improv_Authorize(void); // physical confirmation (Play pressed)
