#include "ConfigWebServer.h"
#include <WiFi.h>
#include <ESP.h>

ConfigWebServer::ConfigWebServer(
    DeviceSettings& settings,
    SettingsStorage& storage,
    WifiConnection& wifi
)
    : server(80),
      settings(settings),
      storage(storage),
      wifi(wifi) {
}

void ConfigWebServer::begin() {
  server.on("/", HTTP_GET, [this]() {
    handleRoot();
  });

  server.on("/", HTTP_POST, [this]() {
    handleSave();
  });

  server.onNotFound([this]() {
    handleNotFound();
  });

  server.begin();
  Serial.println("Configuration Wizard started.");

}

void ConfigWebServer::handleClient() {
  server.handleClient();

}

String ConfigWebServer::htmlEscape(const String& value) {
  String result;
  result.reserve(value.length());

  for (unsigned int i = 0; i < value.length(); i++) {
    switch (value[i]) {
      case '&': result += "&amp;"; break;
      case '<': result += "&lt;"; break;
      case '>': result += "&gt;"; break;
      case '"': result += "&quot;"; break;
      case '\'': result += "&#39;"; break;
      default: result += value[i]; break;

    }
  }

  return result;
}

void ConfigWebServer::handleRoot() {
  server.send(
      200,
      "text/html; charset=utf-8",
      buildPage
  );
}

void ConfigWebServer::handleSave() {
  // Check that the existing form submitted all required fields.
  if (!server.hasArg("name") ||
      !server.hasArg("type") ||
      !server.hasArg("location") ||
      !server.hasArg("ssid") ||
      !server.hasArg("apiUrl") ||
      !server.hasArg("ipMode")) {
    server.send(400, "text/plain", "Required fields are missing.");
    return;
  }

  // Validate a copy before changing the active settings.
  DeviceSettings updated = settings;

  updated.deviceName = server.arg("name");
  updated.deviceType = server.arg("type");
  updated.deviceLocation = server.arg("location");
  updated.wifiSSID = server.arg("ssid");
  updated.apiUrl = server.arg("apiUrl");
  updated.ipMode = server.arg("ipMode");

  if (updated.deviceName.isEmpty() ||
      updated.deviceType.isEmpty() ||
      updated.deviceLocation.isEmpty() ||
      updated.wifiSSID.isEmpty() ||
      updated.apiUrl.isEmpty()) {
    server.send(400, "text/plain", "Required fields cannot be empty.");
    return;
  }

  // Keep the existing password when the field is empty.
  const String newPassword = server.arg("password");

  if (!newPassword.isEmpty()) {
    updated.wifiPassword = newPassword;
  }

  if (updated.ipMode != "dhcp" &&
      updated.ipMode != "static") {
    server.send(400, "text/plain", "Invalid IP mode.");
    return;
  }

  if (updated.ipMode == "static") {
    updated.staticIp = server.arg("staticIp");
    updated.gateway = server.arg("gateway");
    updated.subnet = server.arg("subnet");
    updated.dns1 = server.arg("dns1");
    updated.dns2 = server.arg("dns2");

    IPAddress testAddress;

    if (!testAddress.fromString(updated.staticIp) ||
        !testAddress.fromString(updated.gateway) ||
        !testAddress.fromString(updated.subnet)) {
      server.send(400, "text/plain", "Invalid IP, gateway or subnet.");
      return;
    }

    if ((!updated.dns1.isEmpty() &&
         !testAddress.fromString(updated.dns1)) ||
        (!updated.dns2.isEmpty() &&
         !testAddress.fromString(updated.dns2))) {
      server.send(400, "text/plain", "Invalid DNS address.");
      return;
    }
  }

  // Save all settings, including unchanged MQTT settings.
  settings = updated;
  storage.save(settings);

  server.send(
      200,
      "text/html; charset=utf-8",
      "<!DOCTYPE html><html><body>"
      "<h1>Settings saved</h1>"
      "<p>The device will restart.</p>"
      "</body></html>"
  );

  // Allow time for the response before restarting.
  delay(1200);
  ESP.restart();
}

void ConfigWebServer::handleNotFound() {
  // Redirect unknown paths to the configuration page.
  server.sendHeader("Location", "/");
  server.send(302, "text/plain", "");
}