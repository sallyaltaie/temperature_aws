#include "WifiConnection.h"
#include <WiFi.h>

namespace {
  // Temporary network for web configuration.
  constexpr char SetupSSID[] = "Sally-ESP-Setup";
  constexpr char SetupPassword[] = "";
}

bool WifiConnection::connectToNetwork(
    const DeviceSettings& settings,
    unsigned long timeoutMs
) {
  setupMode = false;

  if (settings.wifiSSID.isEmpty()) {
    Serial.println("WiFi SSID is empty.");
    return false;
  }

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);

  // Configure a static address only when requested.
  if (settings.ipMode == "static") {
    IPAddress localIp;
    IPAddress gateway;
    IPAddress subnet;
    IPAddress dns1;
    IPAddress dns2;

    if (!localIp.fromString(settings.staticIp) ||
        !gateway.fromString(settings.gateway) ||
        !subnet.fromString(settings.subnet)) {
      Serial.println("Invalid static IP, gateway or subnet.");
      return false;
    }

    if (settings.dns1.isEmpty()) {
      dns1 = gateway;
    } else if (!dns1.fromString(settings.dns1)) {
      Serial.println("Invalid primary DNS.");
      return false;
    }

    if (!settings.dns2.isEmpty() &&
        !dns2.fromString(settings.dns2)) {
      Serial.println("Invalid secondary DNS.");
      return false;
    }

    if (!WiFi.config(localIp, gateway, subnet, dns1, dns2)) {
      Serial.println("Could not configure static IP.");
      return false;
    }
  }

  // Connect using the saved WiFi credentials.
  WiFi.begin(
      settings.wifiSSID.c_str(),
      settings.wifiPassword.c_str()
  );

  Serial.print("Connecting to WiFi: ");
  Serial.println(settings.wifiSSID);

  const unsigned long startTime = millis();

  // Wait only until the timeout is reached.
  while (WiFi.status() != WL_CONNECTED &&
         millis() - startTime < timeoutMs) {
    delay(500);
    Serial.print(".");
  }

  Serial.println();

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi connection timed out.");
    return false;
  }

  Serial.println("WiFi connected.");
  Serial.print("IP address: ");
  Serial.println(WiFi.localIP());

  return true;
}

bool WifiConnection::startSetupAccessPoint() {
  // Start the existing web configuration network.
  WiFi.mode(WIFI_AP);

  const bool started = WiFi.softAP(
      SetupSSID,
      SetupPassword
  );

  setupMode = started;

  if (!started) {
    Serial.println("Could not start setup access point.");
    return false;
  }

  Serial.println("Setup access point started.");
  Serial.print("SSID: ");
  Serial.println(SetupSSID);

  Serial.print("Open http://");
  Serial.println(WiFi.softAPIP());

  return true;
}

bool WifiConnection::isSetupMode() const {
  return setupMode;
}