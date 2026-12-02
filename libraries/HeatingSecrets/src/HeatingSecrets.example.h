#pragma once

// Copy this file to HeatingSecrets.h in this same library directory.
// Public release binaries must leave private provisioning values empty.
namespace HeatingSecrets {
inline constexpr char WIFI_SSID[] = "";
inline constexpr char WIFI_PASSWORD[] = "";
inline constexpr char FALLBACK_AP_SSID[] = "FallbackHeatControl";
inline constexpr char FALLBACK_AP_PASSWORD[] = "REPLACE_WITH_A_UNIQUE_SETUP_PASSWORD";
inline constexpr char WEB_USER[] = "admin";
inline constexpr char WEB_PASSWORD[] = "REPLACE_WITH_A_UNIQUE_WEB_PASSWORD";
inline constexpr char CENTRAL_MAC[] = "REPLACE_WITH_CENTRAL_STA_MAC";
inline constexpr char INSTALLATION_PSK[] = "REPLACE_WITH_A_RANDOM_SECRET_OF_AT_LEAST_32_CHARS";
inline constexpr uint8_t WIFI_CHANNEL = 6;
inline constexpr char GITHUB_OWNER[] = "sickplanet";
inline constexpr char GITHUB_REPOSITORY[] = "thermal-anarchy";
inline constexpr char GITHUB_UPDATE_URL[] = "https://github.com/sickplanet/thermal-anarchy";
inline constexpr char RELEASE_CHANNEL[] = "dev";
inline constexpr char OTA_PUBLIC_KEY[] = "";
}

#define HC_INSTALLATION_PSK HeatingSecrets::INSTALLATION_PSK
#define HC_WIFI_SSID HeatingSecrets::WIFI_SSID
#define HC_WIFI_PASSWORD HeatingSecrets::WIFI_PASSWORD
#define HC_AP_SSID HeatingSecrets::FALLBACK_AP_SSID
#define HC_AP_PASSWORD HeatingSecrets::FALLBACK_AP_PASSWORD
#define HC_WEB_USER HeatingSecrets::WEB_USER
#define HC_WEB_PASSWORD HeatingSecrets::WEB_PASSWORD
#define HC_CENTRAL_MAC HeatingSecrets::CENTRAL_MAC
