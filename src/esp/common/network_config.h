#ifndef ESP_COMMON_NETWORK_CONFIG_H
#define ESP_COMMON_NETWORK_CONFIG_H

/**
 * ============================================================================
 *  Wi-Fi transport for the Posture Sense companion app
 * ----------------------------------------------------------------------------
 *  The ESP32 joins the same router as the phone/tablet. No internet access is
 *  required: the app talks to the device over the local network only.
 *
 *  Credentials are intentionally not stored in this tracked header. Create
 *  `common/network_secrets.h` (ignored by Git, see the .example file) or pass
 *  -DWIFI_SSID=... -DWIFI_PASSWORD=... to the build.
 * ============================================================================
 */

#if __has_include("network_secrets.h")
#include "network_secrets.h"
#endif

#ifndef WIFI_SSID
#define WIFI_SSID       ""
#endif
#ifndef WIFI_PASSWORD
#define WIFI_PASSWORD   ""
#endif

// Leave enabled; with empty credentials the network module stays idle and the
// device behaves exactly as before.
#ifndef APP_ENABLE_WIFI
#define APP_ENABLE_WIFI 1
#endif

#define WIFI_HOSTNAME               "posture-sense"
#define WIFI_HTTP_PORT              80
#define WIFI_DISCOVERY_PORT         4210
#define WIFI_RETRY_INTERVAL_MS      10000
#define WIFI_BEACON_INTERVAL_MS     2000

#endif  // ESP_COMMON_NETWORK_CONFIG_H
