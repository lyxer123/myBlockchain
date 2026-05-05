#include "energy_trade.hpp"

#include <cstdio>
#include <cstring>

#include "esp_timer.h"

std::string serialize_trade(const EnergyTradeRecord &trade) {
  char out[256];
  const int written = std::snprintf(
      out, sizeof(out),
      "{\"trade_id\":%llu,\"timestamp_ms\":%llu,\"seller\":%u,"
      "\"buyer\":%u,\"energy_wh\":%u,\"price_micro\":%u,\"sig\":\"%s\"}",
      static_cast<unsigned long long>(trade.trade_id),
      static_cast<unsigned long long>(trade.timestamp_ms),
      static_cast<unsigned>(trade.seller_meter_id),
      static_cast<unsigned>(trade.buyer_meter_id),
      static_cast<unsigned>(trade.energy_wh),
      static_cast<unsigned>(trade.price_microunit_per_wh),
      trade.signature);
  return std::string(out, out + written);
}

EnergyTradeRecord make_demo_trade(uint64_t trade_id) {
  EnergyTradeRecord trade;
  trade.trade_id = trade_id;
  trade.timestamp_ms = static_cast<uint64_t>(esp_timer_get_time() / 1000);
  trade.seller_meter_id = 1001;
  trade.buyer_meter_id = 2001 + static_cast<uint32_t>(trade_id % 5);
  trade.energy_wh = 500 + static_cast<uint32_t>((trade_id * 37) % 1500);
  trade.price_microunit_per_wh = 430;
  std::snprintf(trade.signature, sizeof(trade.signature), "demo-signature-%llu",
                static_cast<unsigned long long>(trade_id));
  return trade;
}
