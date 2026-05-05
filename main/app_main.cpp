#include <string>
#include <vector>

#include "energy_trade.hpp"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "leapchain.h"
#include "nvs_flash.h"
#include "rolling_block_store.hpp"
#include "wifi_exchange.hpp"

#ifndef LEAPCHAIN_BASE
#define LEAPCHAIN_BASE 4
#endif

#ifndef LEAPCHAIN_POW_BITS
#define LEAPCHAIN_POW_BITS 10
#endif

#ifndef LEAPCHAIN_STORE_CAPACITY
#define LEAPCHAIN_STORE_CAPACITY 512
#endif

#ifndef LEAPCHAIN_PSRAM_BATCH
#define LEAPCHAIN_PSRAM_BATCH 16
#endif

#ifndef LEAPCHAIN_WIFI_PORT
#define LEAPCHAIN_WIFI_PORT 33333
#endif

#ifndef LEAPCHAIN_WIFI_SSID
#define LEAPCHAIN_WIFI_SSID ""
#endif

#ifndef LEAPCHAIN_WIFI_PASS
#define LEAPCHAIN_WIFI_PASS ""
#endif

namespace {

constexpr const char *kTag = "leapchain_app";

StoredBlock make_next_stored_block(const StoredBlock &prev,
                                   const std::vector<leapchain::BlockHeader> &headers,
                                   const std::string &body,
                                   uint8_t base,
                                   uint8_t difficulty_bits) {
  StoredBlock block;
  block.body = body;
  block.header.height = prev.header.height + 1;
  block.header.prev_hash = leapchain::hash_header(prev.header);
  block.header.leap_hash =
      leapchain::hash_header(headers[leapchain::leap_target(block.header.height, base)]);
  block.header.data_hash = leapchain::sha256(body);
  while (!leapchain::has_leading_zero_bits(leapchain::hash_header(block.header),
                                           difficulty_bits)) {
    ++block.header.nonce;
  }
  return block;
}

StoredBlock make_genesis_block() {
  StoredBlock block;
  block.body = "{\"genesis\":\"smart-grid-energy-trade\"}";
  block.header = leapchain::make_genesis(block.body);
  return block;
}

std::string make_block_announcement(const StoredBlock &block) {
  return std::string("{\"type\":\"NEW_BLOCK\",\"height\":") +
         std::to_string(block.header.height) + ",\"hash\":\"" +
         leapchain::to_hex(leapchain::hash_header(block.header), 8) + "\",\"data_hash\":\"" +
         leapchain::to_hex(block.header.data_hash, 8) + "\"}";
}

}  // namespace

extern "C" void app_main(void) {
  ESP_ERROR_CHECK(nvs_flash_init());

  ESP_LOGI(kTag, "LeapChain ESP-IDF demo on ESP32-S3 N16R8");
  ESP_LOGI(kTag, "base=%u pow_bits=%u ring_capacity=%u psram_batch=%u",
           LEAPCHAIN_BASE, LEAPCHAIN_POW_BITS, LEAPCHAIN_STORE_CAPACITY,
           LEAPCHAIN_PSRAM_BATCH);
  ESP_LOGI(kTag, "free heap=%u free psram=%u",
           unsigned(heap_caps_get_free_size(MALLOC_CAP_8BIT)),
           unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));

  RollingBlockStore store(LEAPCHAIN_STORE_CAPACITY, LEAPCHAIN_PSRAM_BATCH);
  ESP_ERROR_CHECK(store.begin());

  WifiConfig wifi = {
      .ssid = LEAPCHAIN_WIFI_SSID,
      .password = LEAPCHAIN_WIFI_PASS,
      .udp_port = LEAPCHAIN_WIFI_PORT,
  };
  wifi_exchange_start(wifi);

  std::vector<leapchain::BlockHeader> recent_headers;
  recent_headers.reserve(LEAPCHAIN_STORE_CAPACITY);

  StoredBlock genesis = make_genesis_block();
  recent_headers.push_back(genesis.header);
  ESP_ERROR_CHECK(store.append(genesis));

  StoredBlock prev = genesis;
  for (uint32_t i = 1; i <= 48; ++i) {
    const EnergyTradeRecord trade = make_demo_trade(i);
    StoredBlock block = make_next_stored_block(prev, recent_headers, serialize_trade(trade),
                                               LEAPCHAIN_BASE, LEAPCHAIN_POW_BITS);
    ESP_ERROR_CHECK(store.append(block));
    recent_headers.push_back(block.header);
    if (recent_headers.size() > LEAPCHAIN_STORE_CAPACITY) {
      recent_headers.erase(recent_headers.begin());
    }
    prev = block;

    ESP_LOGI(kTag, "mined trade block height=%u hash=%s data_hash=%s pending=%u persisted=%u",
             unsigned(block.header.height),
             leapchain::to_hex(leapchain::hash_header(block.header), 6).c_str(),
             leapchain::to_hex(block.header.data_hash, 6).c_str(),
             unsigned(store.pending_count()), unsigned(store.persisted_count()));
    wifi_exchange_broadcast_block(make_block_announcement(block));
  }
  ESP_ERROR_CHECK(store.flush());

  StoredBlock latest;
  if (store.load_latest(&latest) == ESP_OK) {
    const auto infix = leapchain::infix_indices(latest.header.height, 10, LEAPCHAIN_BASE);
    ESP_LOGI(kTag, "latest persisted height=%u body=%s", unsigned(latest.header.height),
             latest.body.c_str());
    ESP_LOGI(kTag, "infix proof from latest to height 10 has %u intermediate headers",
             unsigned(infix.size()));
  }
}
