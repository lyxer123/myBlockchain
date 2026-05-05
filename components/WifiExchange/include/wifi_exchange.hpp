#pragma once

#include <cstdint>
#include <string>

#include "esp_err.h"

struct WifiConfig {
  const char *ssid = "";
  const char *password = "";
  uint16_t udp_port = 33333;
};

esp_err_t wifi_exchange_start(const WifiConfig &config);
esp_err_t wifi_exchange_broadcast_block(const std::string &payload);
