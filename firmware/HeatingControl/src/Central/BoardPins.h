#pragma once
// Pin map recovered from the latest CentralUnit configuration. Verify physically.
#define PIN_TFT_CS   33
#define PIN_TFT_DC   27
#define PIN_TFT_RST  26
#define PIN_TFT_SCK  18
#define PIN_TFT_MOSI 23
// Landscape orientation with horizontal mirror corrected for the current panel.
// If the image is upright but upside-down, use 1 instead of 3.
#define HC_TFT_ROTATION 1
#define PIN_I2C_SDA  21
#define PIN_I2C_SCL  22
#define PIN_RELAY    25
#define PIN_BTN_UP   32
#define PIN_BTN_DOWN 19
#define PIN_BTN_LEFT 16
#define PIN_BTN_RIGHT 17
#define PIN_BTN_OK   13
#define PIN_BTN_BACK 14

// DO NOT enable until the transistor stage and relay polarity have been verified.
#define HC_RELAY_OUTPUT_ENABLED 1
#define RELAY_ACTIVE_LEVEL HIGH
#define RELAY_INACTIVE_LEVEL LOW

#define HC_ESPNOW_CHANNEL 6
// POSIX TZ for Romania (EET/EEST with EU daylight-saving transitions).
#define HC_POSIX_TZ "EET-2EEST,M3.5.0/3,M10.5.0/4"
#define HC_SENSOR_POLL_MS 5000UL
#define HC_TELEMETRY_INTERVAL_MS 5000UL
#define HC_UI_REFRESH_MS  1000UL
#define HC_ONLINE_TIMEOUT_MS 300000UL
#define HC_NTP_FRESH_MS 90000UL
#define HC_PAIR_WINDOW_MS 60000UL
