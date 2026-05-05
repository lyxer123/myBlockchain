#include "wifi_exchange.hpp"

#include <cstring>
#include <cstdio>
#include <string>

#include "esp_event.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"
#include "nvs_flash.h"

namespace {

constexpr const char *kTag = "wifi_exchange";
constexpr int kConnectedBit = BIT0;
EventGroupHandle_t s_wifi_events;
uint16_t s_udp_port = 33333;

void wifi_event_handler(void *, esp_event_base_t event_base, int32_t event_id, void *event_data) {
  if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
    esp_wifi_connect();
  } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
    xEventGroupClearBits(s_wifi_events, kConnectedBit);
    esp_wifi_connect();
  } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
    xEventGroupSetBits(s_wifi_events, kConnectedBit);
  }
}

void udp_rx_task(void *) {
  const int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
  if (sock < 0) {
    ESP_LOGE(kTag, "socket create failed");
    vTaskDelete(nullptr);
    return;
  }

  sockaddr_in bind_addr = {};
  bind_addr.sin_family = AF_INET;
  bind_addr.sin_addr.s_addr = htonl(INADDR_ANY);
  bind_addr.sin_port = htons(s_udp_port);
  if (bind(sock, reinterpret_cast<sockaddr *>(&bind_addr), sizeof(bind_addr)) < 0) {
    ESP_LOGE(kTag, "udp bind failed");
    close(sock);
    vTaskDelete(nullptr);
    return;
  }

  char rx[512];
  while (true) {
    sockaddr_in from = {};
    socklen_t from_len = sizeof(from);
    const int len = recvfrom(sock, rx, sizeof(rx) - 1, 0,
                             reinterpret_cast<sockaddr *>(&from), &from_len);
    if (len > 0) {
      rx[len] = '\0';
      ESP_LOGI(kTag, "rx %d bytes from %s: %.96s", len, inet_ntoa(from.sin_addr), rx);
    }
  }
}

}  // namespace

esp_err_t wifi_exchange_start(const WifiConfig &config) {
  if (!config.ssid || config.ssid[0] == '\0') {
    ESP_LOGW(kTag, "WiFi SSID is empty; LAN exchange disabled");
    return ESP_ERR_INVALID_ARG;
  }

  s_udp_port = config.udp_port;
  s_wifi_events = xEventGroupCreate();
  ESP_RETURN_ON_ERROR(esp_netif_init(), kTag, "netif init failed");
  ESP_RETURN_ON_ERROR(esp_event_loop_create_default(), kTag, "event loop failed");
  esp_netif_create_default_wifi_sta();

  wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
  ESP_RETURN_ON_ERROR(esp_wifi_init(&init_cfg), kTag, "wifi init failed");
  ESP_RETURN_ON_ERROR(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                 &wifi_event_handler, nullptr),
                      kTag, "wifi handler failed");
  ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                 &wifi_event_handler, nullptr),
                      kTag, "ip handler failed");

  wifi_config_t wifi_config = {};
  std::snprintf(reinterpret_cast<char *>(wifi_config.sta.ssid),
                sizeof(wifi_config.sta.ssid), "%s", config.ssid);
  std::snprintf(reinterpret_cast<char *>(wifi_config.sta.password),
                sizeof(wifi_config.sta.password), "%s", config.password);
  wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
  wifi_config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;

  ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA), kTag, "set sta failed");
  ESP_RETURN_ON_ERROR(esp_wifi_set_config(WIFI_IF_STA, &wifi_config), kTag, "wifi cfg failed");
  ESP_RETURN_ON_ERROR(esp_wifi_start(), kTag, "wifi start failed");

  xTaskCreate(udp_rx_task, "udp_rx", 4096, nullptr, 5, nullptr);
  return ESP_OK;
}

esp_err_t wifi_exchange_broadcast_block(const std::string &payload) {
  if (!s_wifi_events) {
    return ESP_ERR_INVALID_STATE;
  }
  const EventBits_t bits = xEventGroupWaitBits(s_wifi_events, kConnectedBit, pdFALSE, pdFALSE,
                                               pdMS_TO_TICKS(2000));
  if ((bits & kConnectedBit) == 0) {
    return ESP_ERR_TIMEOUT;
  }

  const int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
  if (sock < 0) {
    return ESP_FAIL;
  }
  int broadcast = 1;
  setsockopt(sock, SOL_SOCKET, SO_BROADCAST, &broadcast, sizeof(broadcast));

  sockaddr_in dest = {};
  dest.sin_family = AF_INET;
  dest.sin_addr.s_addr = inet_addr("255.255.255.255");
  dest.sin_port = htons(s_udp_port);
  const int sent = sendto(sock, payload.data(), payload.size(), 0,
                          reinterpret_cast<sockaddr *>(&dest), sizeof(dest));
  close(sock);
  return sent == static_cast<int>(payload.size()) ? ESP_OK : ESP_FAIL;
}
