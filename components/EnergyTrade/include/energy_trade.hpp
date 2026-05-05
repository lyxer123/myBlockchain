#pragma once

#include <cstdint>
#include <string>

struct EnergyTradeRecord {
  uint64_t trade_id = 0;
  uint64_t timestamp_ms = 0;
  uint32_t seller_meter_id = 0;
  uint32_t buyer_meter_id = 0;
  uint32_t energy_wh = 0;
  uint32_t price_microunit_per_wh = 0;
  char signature[64] = {};
};

std::string serialize_trade(const EnergyTradeRecord &trade);
EnergyTradeRecord make_demo_trade(uint64_t trade_id);
