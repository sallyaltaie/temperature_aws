#include "MqttTelemetry.h"

#include <WiFi.h>
#include <ESP32MQTTClient.h>
#include <esp_idf_version.h>
#include <math.h>
#include "AwsConfig.h"
#include <time.h>
#include <ArduinoJson.h>
#include <atomic>

namespace {
  ESP32MQTTClient mqttClient;
  DeviceSettings* configuration = nullptr;

  bool configured = false;
  bool started = false;

  std::atomic<unsigned long> measurementIntervalMs{60000};

  // Escape text before inserting it into JSON.
  String escapeJson(const String& value) {
    String result;

    for (unsigned int i = 0; i < value.length(); i++) {
      const unsigned char character = value[i];

      if (character == '"' || character == '\\') {
        result += '\\';
        result += static_cast<char>(character);
      } else if (character < 0x20) {
        char escaped[7];
        snprintf(
            escaped,
            sizeof(escaped),
            "\\u%04x",
            static_cast<unsigned int>(character)
        );
        result += escaped;
      } else {
        result += static_cast<char>(character);
      }
    }

    return result;
  }
}

namespace MqttTelemetry {

  unsigned long getMeasurementInterval() {
  return measurementIntervalMs.load();
}

    void begin(DeviceSettings& settings) {
    configuration = &settings;

    // Använd samma identitet och topic som AWS-policyn tillåter.
    settings.deviceId = AwsConfig::ClientId;
    settings.mqttHost = AwsConfig::Endpoint;
    settings.mqttPort = AwsConfig::Port;
    settings.mqttTopic = AwsConfig::Topic;

    mqttClient.setURL(
        AwsConfig::Endpoint,
        AwsConfig::Port,
        "",
        ""
    );

    mqttClient.setMqttClientName(AwsConfig::ClientId);

    // Säker anslutning med server- och klientautentisering.
    mqttClient.setCaCert(AwsConfig::RootCa);
    mqttClient.setClientCert(AwsConfig::DeviceCertificate);
    mqttClient.setKey(AwsConfig::PrivateKey);

    configured = true;

    Serial.println("AWS MQTT configured.");
  }

  void update() {
    if (!configured || started) {
      return;
    }

    if (WiFi.status() != WL_CONNECTED) {
      return;
    }

    static bool timeSyncStarted = false;

    if (!timeSyncStarted) {
      // Korrekt tid behövs för kontroll av TLS-certifikat.
      configTime(0, 0, "pool.ntp.org", "time.google.com");
      timeSyncStarted = true;

      Serial.println("Synchronizing clock...");
    }

    // Vänta på en rimlig tid utan att blockera huvudloopen.
    if (time(nullptr) < 1700000000) {
      return;
    }

    mqttClient.loopStart();
    started = true;

    Serial.println("AWS MQTT connection started.");
  }

  void publishTemperature(float temperature) {
    if (configuration == nullptr || !isfinite(temperature)) {
      return;
    }

    const String escapedId =
        escapeJson(configuration->deviceId);

    char payload[256];

    const int length = snprintf(
        payload,
        sizeof(payload),
        "{\"deviceId\":\"%s\",\"value\":%.1f,\"unit\":\"°C\"}",
        escapedId.c_str(),
        temperature
    );

    if (length < 0 ||
        length >= static_cast<int>(sizeof(payload))) {
      Serial.println("Telemetry message is too large.");
      return;
    }

    // Display the message even when MQTT is unavailable.
    Serial.print("Telemetry: ");
    Serial.println(payload);

    if (!started || !mqttClient.isConnected()) {
      Serial.println("Not sent: MQTT is not connected.");
      return;
    }

    // Publish live measurements without retaining them.
    mqttClient.publish(
        configuration->mqttTopic.c_str(),
        payload,
        0,
        false
    );
  }
}

void onMqttConnect(esp_mqtt_client_handle_t client) {
  if (!mqttClient.isMyTurn(client)) {
    return;
  }

  Serial.println("MQTT connected.");

  mqttClient.subscribe(
      "$aws/things/sensor-c101-temp-01/shadow/update/delta",
      [](const std::string &payload) {
        JsonDocument document;

        DeserializationError error =
            deserializeJson(document, payload.c_str());

        if (error) {
          Serial.println("Could not read shadow JSON.");
          return;
        }

        JsonVariant interval =
            document["state"]["intervalSeconds"];

        // Ignorera meddelanden utan ett positivt heltal.
        if (!interval.is<unsigned long>()) {
          return;
        }

        const unsigned long seconds =
            interval.as<unsigned long>();

        if (seconds < 10 || seconds > 3600) {
          Serial.println(
              "Interval must be between 10 and 3600 seconds."
          );
          return;
        }

        measurementIntervalMs.store(seconds * 1000UL);

        Serial.print("New measurement interval: ");
        Serial.print(seconds);
        Serial.println(" seconds.");
      }
  );
}

// Forward MQTT events to the library.
#if ESP_IDF_VERSION < ESP_IDF_VERSION_VAL(5, 0, 0)
esp_err_t handleMQTT(esp_mqtt_event_handle_t event) {
  mqttClient.onEventCallback(event);
  return ESP_OK;
}
#else
void handleMQTT(
    void* handlerArgs,
    esp_event_base_t base,
    int32_t eventId,
    void* eventData
) {
  auto event =
      static_cast<esp_mqtt_event_handle_t>(eventData);

  mqttClient.onEventCallback(event);
}
#endif