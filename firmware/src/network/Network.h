#pragma once
#include <Arduino.h>

// Network Manager (spec §9) : Wi-Fi station, point d'accès de secours avec
// portail captif, mDNS, API HTTP versionnée et WebSocket.
namespace Net {
void begin(bool forceAp);
void loop(uint32_t now);
bool apActive();
bool staConnected();
String ip();
String apSsid();
void applyHostname();
void applyTime();
}  // namespace Net
