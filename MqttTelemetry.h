#pragma once

#include "DeviceSettings.h"

namespace MqttTelemetry {
  void begin(DeviceSettings& settings);
  void update();
  void publishTemperature(float temperature);
  unsigned long getMeasurementInterval();
}