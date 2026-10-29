#pragma once

#include "DeviceSettings.h"
#include "SettingsStorage.h"

namespace BleConfiguration {
  void begin(DeviceSettings& settings, SettingsStorage& storage);
  void update();
}