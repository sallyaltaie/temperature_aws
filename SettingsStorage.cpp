#include "SettingsStorage.h"
#include <Preferences.h>

void SettingsStorage::load(DeviceSettings& settings) {
  Preferences preferences;

  // Keep defaults if no saved configuration exists.
  if (!preferences.begin("device-config", true)) {
    Serial.println("No saved settings found.");
    return;
  }

  // Load device information.
  settings.deviceId =
      preferences.getString("deviceId", settings.deviceId);
  settings.deviceName =
      preferences.getString("name", "ESP32-S3");
  settings.deviceType =
      preferences.getString("deviceType", "");
  settings.deviceLocation =
      preferences.getString("deviceLocation", "");

  // Load WiFi credentials.
  settings.wifiSSID = preferences.getString("ssid", "");
  settings.wifiPassword = preferences.getString("password", "");

  // Load MQTT settings.
  settings.mqttHost = preferences.getString("mqttHost", "");
  settings.mqttPort =
      preferences.getUShort("mqttPort", settings.mqttPort);
  settings.mqttTopic =
      preferences.getString("mqttTopic", settings.mqttTopic);
  settings.mqttUsername = preferences.getString("mqttUser", "");
  settings.mqttPassword = preferences.getString("mqttPass", "");

  // Load existing web and network settings.
  settings.apiUrl = preferences.getString("apiUrl", "https://");
  settings.ipMode = preferences.getString("ipMode", "dhcp");
  settings.staticIp = preferences.getString("staticIp", "");
  settings.gateway = preferences.getString("gateway", "");
  settings.subnet =
      preferences.getString("subnet", "255.255.255.0");
  settings.dns1 = preferences.getString("dns1", "8.8.8.8");
  settings.dns2 = preferences.getString("dns2", "8.8.4.4");

  preferences.end();
}

void SettingsStorage::save(const DeviceSettings& settings) {
  Preferences preferences;

  if (!preferences.begin("device-config", false)) {
    Serial.println("Could not open settings storage.");
    return;
  }

  // Save device information.
  preferences.putString("deviceId", settings.deviceId);
  preferences.putString("name", settings.deviceName);
  preferences.putString("deviceType", settings.deviceType);
  preferences.putString("deviceLocation", settings.deviceLocation);

  // Save credentials without printing passwords.
  preferences.putString("ssid", settings.wifiSSID);
  preferences.putString("password", settings.wifiPassword);

  // Save MQTT settings.
  preferences.putString("mqttHost", settings.mqttHost);
  preferences.putUShort("mqttPort", settings.mqttPort);
  preferences.putString("mqttTopic", settings.mqttTopic);
  preferences.putString("mqttUser", settings.mqttUsername);
  preferences.putString("mqttPass", settings.mqttPassword);

  // Save existing web and network settings.
  preferences.putString("apiUrl", settings.apiUrl);
  preferences.putString("ipMode", settings.ipMode);
  preferences.putString("staticIp", settings.staticIp);
  preferences.putString("gateway", settings.gateway);
  preferences.putString("subnet", settings.subnet);
  preferences.putString("dns1", settings.dns1);
  preferences.putString("dns2", settings.dns2);

  preferences.end();
}