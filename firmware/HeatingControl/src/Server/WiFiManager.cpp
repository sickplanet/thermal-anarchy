#include "WiFiManager.h"
#include <WiFi.h>
#include <esp_wifi.h>
#include <string.h>

namespace {
constexpr uint32_t fallbackDelayMs = 60000;
constexpr uint32_t connectTimeoutMs = 15000;
constexpr uint32_t retryDelayMs = 30000;
constexpr uint32_t reconnectDelayMs = 10000;
constexpr uint32_t apGraceMs = 120000;

void onStationDisconnected(WiFiEvent_t, WiFiEventInfo_t info) {
  Serial.printf("[WiFi] Station disconnected, reason %u\n", (unsigned)info.wifi_sta_disconnected.reason);
}
}

uint32_t HCRoomWiFiManager::nextReconnectDelay() {
  if (reconnectFailures_<3) ++reconnectFailures_;
  return reconnectDelayMs*reconnectFailures_;
}

bool HCRoomWiFiManager::begin(const HCNetworkConfig& c, uint8_t ch) {
  config_=c;
  channel_=ch;
  WiFi.persistent(false);
  if (!WiFi.setAutoReconnect(false)) Serial.println("[WiFi] Could not disable automatic reconnect");
  WiFi.onEvent(onStationDisconnected, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  if (!WiFi.mode(WIFI_STA)) {
    Serial.println("[WiFi] Failed to start Wi-Fi");
    return false;
  }
  if (!WiFi.setHostname("roomunit")) Serial.println("[WiFi] Failed to set hostname");
  if (!WiFi.setSleep(false)) Serial.println("[WiFi] Could not disable radio power saving");
  WiFi.setMinSecurity((wifi_auth_mode_t)c.minSecurity);
  WiFi.disconnect(false, false);
  if (!restoreChannel()) return false;
  disconnectedAt_=millis();
  retryAt_=disconnectedAt_;
  if (!config_.ssid[0]) startAp();
  return true;
}

bool HCRoomWiFiManager::restoreChannel() { return WiFi.status()==WL_CONNECTED || channel_==0 || esp_wifi_set_channel(channel_, WIFI_SECOND_CHAN_NONE)==ESP_OK; }

void HCRoomWiFiManager::startAp() {
  if (apMode_) return;
  uint32_t now=millis();
  if ((int32_t)(now-apRetryAt_)<0) return;
  apRetryAt_=now+retryDelayMs;
  if (strlen(config_.apPassword)<8 || strncmp(config_.apPassword,"REPLACE_",8)==0 || !config_.apSsid[0]) {
    Serial.println("[WiFi] Fallback AP requires an SSID and WPA2 password");
    return;
  }
  if (!restoreChannel()) return;
  if (!WiFi.softAP(config_.apSsid,config_.apPassword,channel_==0?1:channel_,false,4)) {
    Serial.println("[WiFi] Failed to start fallback AP");
    return;
  }
  apMode_=true;
  if (!dns_.start(53,"*",WiFi.softAPIP())) Serial.println("[WiFi] Captive DNS failed to start");
  Serial.printf("[WiFi] Fallback AP ready at %s on channel %u\n",WiFi.softAPIP().toString().c_str(),channel_);
}

void HCRoomWiFiManager::tick() {
  if (apMode_) dns_.processNextRequest();
  uint32_t now=millis();
  bool connected=isStaConnected();
  if (connected) {
    uint8_t actualChannel=WiFi.channel();
    if(actualChannel!=channel_) {
      channel_=actualChannel;
      Serial.printf("[WiFi] Associated channel changed to %u\n",channel_);
    }
    connecting_=false;
    reconnectFailures_=0;
    if (!wasConnected_) {
      connectedAt_=now;
      Serial.printf("[WiFi] Connected: %s, channel %u\n",WiFi.localIP().toString().c_str(),WiFi.channel());
    }
    wasConnected_=true;
    if (apMode_ && (uint32_t)(now-connectedAt_)>=apGraceMs && WiFi.softAPgetStationNum()==0) {
      dns_.stop();
      WiFi.softAPdisconnect(true);
      apMode_=false;
      Serial.println("[WiFi] Fallback AP stopped");
    }
    return;
  }
  if (wasConnected_) {
    wasConnected_=false;
    disconnectedAt_=now;
    retryAt_=now;
    wifi_ap_record_t ap{};
    if (esp_wifi_sta_get_ap_info(&ap)==ESP_OK) {
      connecting_=true;
      attemptAt_=now;
      Serial.println("[WiFi] Waiting for IP address");
    } else {
      Serial.println("[WiFi] Router disconnected; reconnecting");
    }
  }
  if (connecting_ && ((uint32_t)(now-attemptAt_)>=connectTimeoutMs ||
      (!apMode_ && (uint32_t)(now-disconnectedAt_)>=fallbackDelayMs))) {
    WiFi.disconnect(false,false);
    connecting_=false;
    retryAt_=now+nextReconnectDelay();
    Serial.println("[WiFi] Connection attempt timed out");
  }
  if (!connecting_) {
    restoreChannel();
    if (!apMode_ && (!config_.ssid[0] || (uint32_t)(now-disconnectedAt_)>=fallbackDelayMs)) startAp();
    if (config_.ssid[0] && (int32_t)(now-retryAt_)>=0) {
      Serial.printf("[WiFi] Connecting on channel %u\n",channel_);
      WiFi.begin(config_.ssid,config_.password);
      connecting_=true;
      attemptAt_=now;
    }
  }
}

bool HCRoomWiFiManager::isStaConnected() const { return WiFi.status()==WL_CONNECTED; }
uint8_t HCRoomWiFiManager::channel() const { return isStaConnected()?WiFi.channel():channel_; }
String HCRoomWiFiManager::activeIp() const { return isStaConnected()?staIp():(apMode_?apIp():String("0.0.0.0")); }
String HCRoomWiFiManager::staIp() const { return isStaConnected()?WiFi.localIP().toString():String("0.0.0.0"); }
String HCRoomWiFiManager::apIp() const { return apMode_?WiFi.softAPIP().toString():String("0.0.0.0"); }
String HCRoomWiFiManager::ssid() const { return isStaConnected()?WiFi.SSID():(apMode_?WiFi.softAPSSID():String("")); }
int32_t HCRoomWiFiManager::rssi() const { return isStaConnected()?WiFi.RSSI():0; }
