#pragma once
#ifndef HC_DISPLAY_ENABLED
#define HC_DISPLAY_ENABLED 1
#endif
#define HC_DHT_PIN 4
#define HC_TFT_CS 5
#define HC_TFT_DC 21
#define HC_TFT_RST 22
#define HC_TFT_SCK 18
#define HC_TFT_MOSI 23
#ifndef HC_TFT_ROTATION
#define HC_TFT_ROTATION 1
#endif
#define HC_ESPNOW_CHANNEL 6
#ifndef HC_DEVICE_ID
#define HC_DEVICE_ID 2
#endif
#ifndef HC_DEVICE_NAME
#define HC_DEVICE_NAME "RoomNode 2"
#endif
#define HC_SENSOR_INTERVAL_MS 5000UL
#define HC_PAIR_RETRY_MS 5000UL
