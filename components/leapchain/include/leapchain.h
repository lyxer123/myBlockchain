#ifndef LEAPCHAIN_H_
#define LEAPCHAIN_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace leapchain {

using Hash256 = std::array<uint8_t, 32>;

struct BlockHeader {
  uint32_t height = 0;
  Hash256 prev_hash{};
  Hash256 leap_hash{};
  Hash256 data_hash{};
  uint32_t nonce = 0;
};

struct ProofStep {
  uint32_t height = 0;
  BlockHeader header;
};

Hash256 sha256(const uint8_t *data, size_t len);
Hash256 sha256(const std::string &text);
std::string to_hex(const Hash256 &hash, size_t prefix_bytes = 32);

Hash256 hash_header(const BlockHeader &header);
uint64_t pow_u64(uint8_t base, uint8_t exp);
uint64_t leap_width(uint32_t height, uint8_t base);
uint32_t leap_target(uint32_t height, uint8_t base);

bool has_leading_zero_bits(const Hash256 &hash, uint8_t bits);
BlockHeader make_genesis(const std::string &data);
BlockHeader make_next_block(const std::vector<BlockHeader> &chain,
                            const std::string &data,
                            uint8_t base,
                            uint8_t difficulty_bits);

std::vector<BlockHeader> build_demo_chain(size_t count,
                                          uint8_t base,
                                          uint8_t difficulty_bits);

std::vector<uint32_t> infix_indices(uint32_t head_height,
                                    uint32_t target_height,
                                    uint8_t base);

std::vector<uint32_t> suffix_indices(uint32_t head_height,
                                     uint32_t target_height,
                                     uint8_t base,
                                     size_t min_pow_blocks);

std::vector<ProofStep> make_proof(const std::vector<BlockHeader> &chain,
                                  const std::vector<uint32_t> &middle_indices);

bool verify_inclusion(const BlockHeader &target,
                      const BlockHeader &known_head,
                      const std::vector<ProofStep> &proof,
                      const std::string &target_data,
                      uint8_t base);

bool verify_pow_suffix(const BlockHeader &target,
                       const BlockHeader &known_head,
                       const std::vector<ProofStep> &proof,
                       uint8_t base,
                       uint8_t difficulty_bits,
                       size_t min_pow_blocks);

}  // namespace leapchain

#endif  // LEAPCHAIN_H_
