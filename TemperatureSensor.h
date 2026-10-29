#pragma once

#include <Arduino.h>
#include <DHT.h>

class TemperatureSensor {
public:
  TemperatureSensor(uint8_t pin, uint8_t type);

  void begin();
  float readTemperature();

private:
  DHT dht;
};