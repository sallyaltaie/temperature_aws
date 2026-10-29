#pragma once

#include <Arduino.h>

struct DeviceSettings {
  // Device information.
  String deviceId = "sally-sensor-01";
  String deviceName;
  String deviceType;
  String deviceLocation;

  // WiFi credentials.
  String wifiSSID;
  String wifiPassword;

  // MQTT settings.
  String mqttHost;
  uint16_t mqttPort = 1883;
  String mqttTopic = "telemetry/sally-sensor-01";
  String mqttUsername;
  String mqttPassword;

  // Existing web and network settings.
  String apiUrl;
  String ipMode = "dhcp";
  String staticIp;
  String gateway;
  String subnet = "255.255.255.0";
  String dns1;
  String dns2;
};