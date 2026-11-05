#include <math.h>

#include "DeviceSettings.h"
#include "SettingsStorage.h"
#include "WifiConnection.h"
#include "ConfigWebServer.h"
#include "TemperatureSensor.h"
#include "MqttTelemetry.h"
#include "BleConfiguration.h"

DeviceSettings settings;
SettingsStorage storage;
WifiConnection wifiConnection;

ConfigWebServer configWebServer(
    settings,
    storage,
    wifiConnection
);

// Use GPIO48 on the ESP32-S3 connected to the DHT11.
TemperatureSensor temperatureSensor(48, DHT11);

// constexpr unsigned long MeasurementInterval = 60000;
unsigned long lastMeasurement = 0;

constexpr int BootButtonPin = 0;

void updateBootButton() {
  static int previousReading = HIGH;
  static int stableState = HIGH;
  static unsigned long lastChange = 0;

  const int reading = digitalRead(BootButtonPin);
  const unsigned long now = millis();

  // Restart the debounce timer when the input changes.
  if (reading != previousReading) {
    lastChange = now;
    previousReading = reading;
  }

  // Accept the new state after 50 milliseconds without changes.
  if (now - lastChange >= 50 && reading != stableState) {
    stableState = reading;

    if (stableState == LOW) {
      Serial.println("BOOT button pressed.");
      MqttTelemetry::publishButtonPressed();
    }
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(BootButtonPin, INPUT_PULLUP);
  delay(2000);

  temperatureSensor.begin();
  storage.load(settings);

  BleConfiguration::begin(settings, storage);
  MqttTelemetry::begin(settings);

  Serial.print("Device ID: ");
  Serial.println(settings.deviceId);

  bool connected = false;

  if (!settings.wifiSSID.isEmpty()) {
    connected = wifiConnection.connectToNetwork(
        settings,
        15000
    );
  }

  // Keep the existing web configuration available.
  if (!connected) {
    wifiConnection.startSetupAccessPoint();
  }

  configWebServer.begin();

  Serial.println("Temperature application started.");
}

void loop() {
  updateBootButton();
  configWebServer.handleClient();
  
  BleConfiguration::update();
  MqttTelemetry::update();

  const unsigned long now = millis();

  if (now - lastMeasurement <
    MqttTelemetry::getMeasurementInterval()) {
  return;
}

  lastMeasurement = now;

  const float temperature =
      temperatureSensor.readTemperature();

  if (isnan(temperature)) {
    Serial.println("Could not read temperature.");
    return;
  }

  Serial.print("Device: ");
  Serial.println(settings.deviceId);

  Serial.print("Temperature: ");
  Serial.print(temperature, 1);
  Serial.println(" °C");

  MqttTelemetry::publishTemperature(temperature);
}