#include <Arduino.h>

#include "leapchain.hpp"

#ifndef LEAPCHAIN_DEMO_BLOCKS
#define LEAPCHAIN_DEMO_BLOCKS 96
#endif

#ifndef LEAPCHAIN_BASE
#define LEAPCHAIN_BASE 4
#endif

#ifndef LEAPCHAIN_POW_BITS
#define LEAPCHAIN_POW_BITS 10
#endif

namespace {

void print_indices(const char *label, const std::vector<uint32_t> &indices) {
  Serial.print(label);
  Serial.print(" [");
  for (size_t i = 0; i < indices.size(); ++i) {
    if (i) {
      Serial.print(", ");
    }
    Serial.print(indices[i]);
  }
  Serial.println("]");
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(1500);

  constexpr uint8_t base = LEAPCHAIN_BASE;
  constexpr uint8_t difficulty = LEAPCHAIN_POW_BITS;
  constexpr size_t blocks = LEAPCHAIN_DEMO_BLOCKS;
  constexpr uint32_t target_height = 10;
  constexpr size_t suffix_security_m = 20;

  Serial.println();
  Serial.println("LeapChain ESP32 demo");
  Serial.printf("base=%u blocks=%u pow_leading_zero_bits=%u\n",
                base, unsigned(blocks), difficulty);

  const uint32_t start_ms = millis();
  const auto chain = leapchain::build_demo_chain(blocks, base, difficulty);
  const uint32_t build_ms = millis() - start_ms;

  const auto &target = chain[target_height];
  const auto &head = chain.back();
  const std::string target_data = "firmware-hash-" + std::to_string(target_height);

  const auto infix = leapchain::infix_indices(head.height, target.height, base);
  const auto infix_proof = leapchain::make_proof(chain, infix);
  const bool inclusion_ok =
      leapchain::verify_inclusion(target, head, infix_proof, target_data, base);

  const auto suffix =
      leapchain::suffix_indices(head.height, target.height, base, suffix_security_m);
  const auto suffix_proof = leapchain::make_proof(chain, suffix);
  const bool suffix_ok = leapchain::verify_pow_suffix(
      target, head, suffix_proof, base, difficulty, suffix_security_m);

  Serial.printf("chain built in %u ms\n", unsigned(build_ms));
  Serial.printf("target=%u head=%u distance=%u\n",
                unsigned(target.height), unsigned(head.height),
                unsigned(head.height - target.height));
  Serial.printf("target data hash=%s...\n",
                leapchain::to_hex(target.data_hash, 6).c_str());
  Serial.printf("head hash=%s...\n", leapchain::to_hex(leapchain::hash_header(head), 6).c_str());
  print_indices("infix proof", infix);
  Serial.printf("infix blocks=%u verify=%s\n",
                unsigned(infix_proof.size()), inclusion_ok ? "OK" : "FAIL");
  print_indices("suffix proof", suffix);
  Serial.printf("suffix blocks=%u required_m=%u verify=%s\n",
                unsigned(suffix_proof.size()), unsigned(suffix_security_m),
                suffix_ok ? "OK" : "FAIL");
}

void loop() {
  delay(1000);
}

