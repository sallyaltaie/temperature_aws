#include "BleConfiguration.h"

#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <ESP.h>
#include <mutex>

namespace {
  // UUIDs for the BLE service and each setting.
  constexpr char ServiceUuid[] =
      "b1c2f093-10c5-46b7-a14c-af9c35a2851a";

  constexpr char DeviceIdUuid[] =
      "b1c2f094-10c5-46b7-a14c-af9c35a2851a";

  constexpr char SaveUuid[] =
      "b1c2f095-10c5-46b7-a14c-af9c35a2851a";

  constexpr char WifiSsidUuid[] =
      "b1c2f096-10c5-46b7-a14c-af9c35a2851a";

  constexpr char WifiPasswordUuid[] =
      "b1c2f097-10c5-46b7-a14c-af9c35a2851a";

  constexpr char MqttHostUuid[] =
      "b1c2f098-10c5-46b7-a14c-af9c35a2851a";

  constexpr char MqttPortUuid[] =
      "b1c2f099-10c5-46b7-a14c-af9c35a2851a";

  constexpr char MqttTopicUuid[] =
      "b1c2f09a-10c5-46b7-a14c-af9c35a2851a";

  constexpr char MqttUsernameUuid[] =
      "b1c2f09b-10c5-46b7-a14c-af9c35a2851a";

  constexpr char MqttPasswordUuid[] =
      "b1c2f09c-10c5-46b7-a14c-af9c35a2851a";

  DeviceSettings* activeSettings = nullptr;
  SettingsStorage* settingsStorage = nullptr;

  // Saved settings and changes that have not been saved yet.
  DeviceSettings savedSettings;
  DeviceSettings pendingSettings;

  bool saveRequested = false;
  bool invalidWrite = false;
  String status = "ready";

  // Protect settings shared between BLE callbacks and the main loop.
  std::mutex settingsMutex;

  bool validDeviceId(const String& value) {
    if (value.isEmpty() || value.length() > 64) {
      return false;
    }

    for (unsigned int i = 0; i < value.length(); i++) {
      char c = value[i];

      bool allowed =
          (c >= 'a' && c <= 'z') ||
          (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') ||
          c == '-' || c == '_' || c == '.';

      if (!allowed) {
        return false;
      }
    }

    return true;
  }

  bool validPort(const String& value) {
    if (value.isEmpty() || value.length() > 5) {
      return false;
    }

    for (unsigned int i = 0; i < value.length(); i++) {
      if (value[i] < '0' || value[i] > '9') {
        return false;
      }
    }

    long port = value.toInt();
    return port >= 1 && port <= 65535;
  }

  // Copy a text value if it does not exceed the length limit.
  bool setText(String& setting, const String& value, int maxLength) {
    if (value.length() > maxLength) {
      return false;
    }

    setting = value;
    return true;
  }

  class ConfigurationCallbacks : public BLECharacteristicCallbacks {
    void onRead(BLECharacteristic* characteristic) override {
      String uuid = characteristic->getUUID().toString().c_str();

      std::lock_guard<std::mutex> lock(settingsMutex);

      // Read saved values, not pending changes.
      String value;

      if (uuid == DeviceIdUuid) {
        value = savedSettings.deviceId;
      } else if (uuid == WifiSsidUuid) {
        value = savedSettings.wifiSSID;
      } else if (uuid == MqttHostUuid) {
        value = savedSettings.mqttHost;
      } else if (uuid == MqttPortUuid) {
        value = String(savedSettings.mqttPort);
      } else if (uuid == MqttTopicUuid) {
        value = savedSettings.mqttTopic;
      } else if (uuid == MqttUsernameUuid) {
        value = savedSettings.mqttUsername;
      } else if (uuid == SaveUuid) {
        value = status;
      }

      characteristic->setValue(value.c_str());
    }

    void onWrite(BLECharacteristic* characteristic) override {
      String uuid = characteristic->getUUID().toString().c_str();
      String value = characteristic->getValue().c_str();

      std::lock_guard<std::mutex> lock(settingsMutex);

      // Clear passwords from the characteristic value.
      if (uuid == WifiPasswordUuid || uuid == MqttPasswordUuid) {
        characteristic->setValue("");
      }

      if (saveRequested) {
        return;
      }

      if (uuid == SaveUuid) {
        if (value == "save" && !invalidWrite) {
          saveRequested = true;
          status = "saving";
        } else {
          invalidWrite = true;
          status = "error";
        }
        return;
      }

      bool valid = true;

      if (uuid == DeviceIdUuid) {
        valid = validDeviceId(value);

        if (valid) {
          pendingSettings.deviceId = value;
        }
      } else if (uuid == WifiSsidUuid) {
        valid = setText(pendingSettings.wifiSSID, value, 32);
      } else if (uuid == WifiPasswordUuid) {
        // Keep the existing password if the new value is empty.
        if (!value.isEmpty()) {
          valid = setText(pendingSettings.wifiPassword, value, 64);
        }
      } else if (uuid == MqttHostUuid) {
        valid = setText(pendingSettings.mqttHost, value, 253);
      } else if (uuid == MqttPortUuid) {
        valid = validPort(value);

        if (valid) {
          pendingSettings.mqttPort = value.toInt();
        }
      } else if (uuid == MqttTopicUuid) {
        valid =
            !value.isEmpty() &&
            value.indexOf('+') == -1 &&
            value.indexOf('#') == -1;

        if (valid) {
          valid = setText(pendingSettings.mqttTopic, value, 128);
        }
      } else if (uuid == MqttUsernameUuid) {
        valid = setText(pendingSettings.mqttUsername, value, 128);
      } else if (uuid == MqttPasswordUuid) {
        if (!value.isEmpty()) {
          valid = setText(pendingSettings.mqttPassword, value, 128);
        }
      } else {
        valid = false;
      }

      if (!valid) {
        invalidWrite = true;
        status = "error";
        Serial.println("Invalid setting. Reconnect and try again.");
      } else if (!invalidWrite) {
        status = "staged";
      }
    }
  };

  class ServerCallbacks : public BLEServerCallbacks {
    void onConnect(BLEServer* server) override {
      std::lock_guard<std::mutex> lock(settingsMutex);

      if (!saveRequested) {
        pendingSettings = savedSettings;
        invalidWrite = false;
        status = "ready";
      }
    }

    void onDisconnect(BLEServer* server) override {
      {
        std::lock_guard<std::mutex> lock(settingsMutex);

        // Discard unsaved changes when the connection ends.
        if (!saveRequested) {
          pendingSettings = savedSettings;
          invalidWrite = false;
          status = "ready";
        }
      }

      BLEDevice::startAdvertising();
    }
  };

  // Create a readable and writable characteristic.
  // Password characteristics are write-only.
  void addCharacteristic(
      BLEService* service,
      const char* uuid,
      ConfigurationCallbacks* callbacks,
      bool password = false
  ) {
    uint32_t properties = BLECharacteristic::PROPERTY_WRITE;

    if (!password) {
      properties |= BLECharacteristic::PROPERTY_READ;
    }

    BLECharacteristic* characteristic =
        service->createCharacteristic(uuid, properties);

    characteristic->setCallbacks(callbacks);
  }
}

namespace BleConfiguration {
  void begin(DeviceSettings& settings, SettingsStorage& storage) {
    activeSettings = &settings;
    settingsStorage = &storage;

    savedSettings = settings;
    pendingSettings = settings;

    String bluetoothName = "Sally-ESP-" + settings.deviceId;
    BLEDevice::init(bluetoothName.c_str());

    BLEServer* server = BLEDevice::createServer();
    server->setCallbacks(new ServerCallbacks());

    BLEService* service =
        server->createService(BLEUUID(ServiceUuid), 40);

    auto* callbacks = new ConfigurationCallbacks();

    addCharacteristic(service, DeviceIdUuid, callbacks);
    addCharacteristic(service, WifiSsidUuid, callbacks);
    addCharacteristic(service, WifiPasswordUuid, callbacks, true);
    addCharacteristic(service, MqttHostUuid, callbacks);
    addCharacteristic(service, MqttPortUuid, callbacks);
    addCharacteristic(service, MqttTopicUuid, callbacks);
    addCharacteristic(service, MqttUsernameUuid, callbacks);
    addCharacteristic(service, MqttPasswordUuid, callbacks, true);
    addCharacteristic(service, SaveUuid, callbacks);

    service->start();

    BLEAdvertising* advertising = BLEDevice::getAdvertising();
    advertising->addServiceUUID(ServiceUuid);
    advertising->setScanResponse(true);

    BLEDevice::startAdvertising();

    Serial.print("BLE configuration started. Name: ");
    Serial.println(bluetoothName);
  }

  void update() {
    DeviceSettings newSettings;

    {
      std::lock_guard<std::mutex> lock(settingsMutex);

      if (!saveRequested) {
        return;
      }

      newSettings = pendingSettings;
    }

    *activeSettings = newSettings;
    settingsStorage->save(*activeSettings);

    Serial.println("Configuration save requested. Restarting.");

    delay(500);
    ESP.restart();
  }
}