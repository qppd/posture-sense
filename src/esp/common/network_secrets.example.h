#ifndef ESP_COMMON_NETWORK_SECRETS_EXAMPLE_H
#define ESP_COMMON_NETWORK_SECRETS_EXAMPLE_H

// Copy this file to network_secrets.h (same folder) and fill in your router.
// network_secrets.h is ignored by Git and must never be committed.
//
// The phone and the ESP32 must be on the same router/SSID. Internet access is
// not required; the app talks to the device over the local network.

#define WIFI_SSID       "YOUR_ROUTER_SSID"
#define WIFI_PASSWORD   "YOUR_ROUTER_PASSWORD"

#endif  // ESP_COMMON_NETWORK_SECRETS_EXAMPLE_H
