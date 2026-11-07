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

    // Use the same identity and topic allowed by the AWS policy.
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

    // Secure the connection with server and client authentication.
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
      // Accurate time is required to validate TLS certificates.
      configTime(0, 0, "pool.ntp.org", "time.google.com");
      timeSyncStarted = true;

      Serial.println("Synchronizing clock...");
    }

    // Wait for a reasonable time without blocking the main loop.
    if (time(nullptr) < 1700000000) {
      return;
    }

    mqttClient.loopStart();
    started = true;

    Serial.println("AWS MQTT connection started.");
  }

void publishButtonPressed() {
  if (configuration == nullptr || !mqttClient.isConnected()) {
    Serial.println("Button event not sent: MQTT is disconnected.");
    return;
  }

  String topic = "events/";
  topic += configuration->deviceId;
  topic += "/button";

  JsonDocument event;
  event["deviceId"] = configuration->deviceId;
  event["event"] = "button_pressed";

  String payload;
  serializeJson(event, payload);

  mqttClient.publish(topic.c_str(), payload.c_str(), 0, false);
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

void handleShadowMessage(
    const std::string &payload,
    bool fullShadow
) {
  JsonDocument document;

  if (deserializeJson(document, payload.c_str())) {
    Serial.println("Could not read shadow JSON.");
    return;
  }

  JsonVariant interval;

  if (fullShadow) {
    // The /get response contains the full shadow document.
    interval = document["state"]["desired"]["intervalSeconds"];
  } else {
    // A delta contains only the changes.
    interval = document["state"]["intervalSeconds"];
  }

  if (!interval.is<unsigned long>()) {
    return;
  }

  const unsigned long seconds = interval.as<unsigned long>();

  if (seconds < 10 || seconds > 3600) {
    Serial.println("Interval must be between 10 and 3600 seconds.");
    return;
  }

  measurementIntervalMs.store(seconds * 1000UL);

  Serial.print("New measurement interval: ");
  Serial.print(seconds);
  Serial.println(" seconds.");

  // Report the applied interval to AWS.
  JsonDocument reported;
  reported["state"]["reported"]["intervalSeconds"] = seconds;

  String message;
  serializeJson(reported, message);

  mqttClient.publish(
      "$aws/things/sensor-c101-temp-01/shadow/update",
      message.c_str(),
      0,
      false
  );
}

void onMqttConnect(esp_mqtt_client_handle_t client) {
  if (!mqttClient.isMyTurn(client)) {
    return;
  }

  Serial.println("MQTT connected.");

  // Receive future changes.
  mqttClient.subscribe(
      "$aws/things/sensor-c101-temp-01/shadow/update/delta",
      [](const std::string &payload) {
        handleShadowMessage(payload, false);
      }
  );

  // Receive the saved shadow document.
  mqttClient.subscribe(
      "$aws/things/sensor-c101-temp-01/shadow/get/accepted",
      [](const std::string &payload) {
        Serial.println("Saved shadow received.");
        handleShadowMessage(payload, true);
      }
  );

  // Display any errors from the shadow request.
  mqttClient.subscribe(
      "$aws/things/sensor-c101-temp-01/shadow/get/rejected",
      [](const std::string &payload) {
        Serial.println("Could not get shadow:");
        Serial.println(payload.c_str());
      }
  );
}

void handleMQTT(
    void* handlerArgs,
    esp_event_base_t base,
    int32_t eventId,
    void* eventData
) {

  auto event =
      static_cast<esp_mqtt_event_handle_t>(eventData);

  if (!mqttClient.isMyTurn(event->client)) {
    return;
  }

  static unsigned int confirmedSubscriptions = 0;
  constexpr unsigned int requiredSubscriptions = 3;

  // Reset the count for each new connection.
  if (event->event_id == MQTT_EVENT_CONNECTED ||
      event->event_id == MQTT_EVENT_DISCONNECTED) {
    confirmedSubscriptions = 0;
  }

  // Keep forwarding events to the MQTT library.
  mqttClient.onEventCallback(event);

  if (event->event_id != MQTT_EVENT_SUBSCRIBED) {
    return;
  }

  if (confirmedSubscriptions >= requiredSubscriptions) {
    return;
  }

  confirmedSubscriptions++;

  Serial.print("MQTT subscription acknowledged: ");
  Serial.println(confirmedSubscriptions);

  if (confirmedSubscriptions < requiredSubscriptions) {
    return;
  }

  // Request the shadow after all three subscription acknowledgements.
  const bool sent = mqttClient.publish(
      "$aws/things/sensor-c101-temp-01/shadow/get",
      "{}",
      1,
      false
  );

  if (sent) {
    Serial.println("Requesting saved shadow...");
  } else {
    Serial.println("Could not submit shadow request.");
  }
}