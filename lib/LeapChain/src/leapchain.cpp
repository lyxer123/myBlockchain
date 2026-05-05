#include "leapchain.hpp"

#include <algorithm>
#include <cstring>
#include <limits>

namespace leapchain {
namespace {

constexpr uint32_t kSha256Init[8] = {
    0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
    0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};

constexpr uint32_t kSha256K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu,
    0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u, 0xd807aa98u, 0x12835b01u,
    0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u,
    0xc19bf174u, 0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau, 0x983e5152u,
    0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u,
    0x06ca6351u, 0x14292967u, 0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu,
    0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u,
    0xd6990624u, 0xf40e3585u, 0x106aa070u, 0x19a4c116u, 0x1e376c08u,
    0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu,
    0x682e6ff3u, 0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};

uint32_t rotr(uint32_t value, uint32_t bits) {
  return (value >> bits) | (value << (32u - bits));
}

uint32_t load_be32(const uint8_t *p) {
  return (uint32_t(p[0]) << 24u) | (uint32_t(p[1]) << 16u) |
         (uint32_t(p[2]) << 8u) | uint32_t(p[3]);
}

void store_be32(uint8_t *p, uint32_t value) {
  p[0] = uint8_t(value >> 24u);
  p[1] = uint8_t(value >> 16u);
  p[2] = uint8_t(value >> 8u);
  p[3] = uint8_t(value);
}

void put_u32_le(std::vector<uint8_t> &out, uint32_t value) {
  out.push_back(uint8_t(value));
  out.push_back(uint8_t(value >> 8u));
  out.push_back(uint8_t(value >> 16u));
  out.push_back(uint8_t(value >> 24u));
}

void put_hash(std::vector<uint8_t> &out, const Hash256 &hash) {
  out.insert(out.end(), hash.begin(), hash.end());
}

std::vector<uint32_t> path_with_endpoints(uint32_t head_height,
                                          uint32_t target_height,
                                          uint8_t base,
                                          size_t min_pow_blocks) {
  std::vector<uint32_t> path;
  path.push_back(head_height);
  if (base < 2 || target_height > head_height) {
    return path;
  }

  while (path.back() > target_height) {
    const uint32_t last = path.back();
    const uint32_t dist = last - target_height;
    uint8_t e = 0;
    uint64_t width = 1;
    while (width <= dist / base) {
      width *= base;
      ++e;
    }

    if (e > 0) {
      const uint32_t steps = (last + base - (e % base)) % base;
      for (uint32_t i = 0; i < steps && path.back() > target_height; ++i) {
        path.push_back(path.back() - 1);
      }
    }

    const uint32_t available = path.back() - target_height;
    width = pow_u64(base, e);
    uint32_t leaps = 0;
    if (e == 0) {
      leaps = available;
    } else if (min_pow_blocks == 0) {
      leaps = available / uint32_t(width);
    } else {
      const int64_t numerator =
          int64_t(available) - int64_t(min_pow_blocks) + int64_t(path.size()) - 1;
      const int64_t denominator = int64_t(width) - 1;
      leaps = numerator > 0 ? uint32_t(numerator / denominator) : 0;
      leaps = std::min<uint32_t>(leaps, available / uint32_t(width));
    }

    if (leaps == 0 && path.back() > target_height) {
      path.push_back(path.back() - 1);
      continue;
    }

    for (uint32_t j = 0; j < leaps && path.back() > target_height; ++j) {
      path.push_back(path.back() - uint32_t(width));
    }
  }
  return path;
}

bool header_links_to(const BlockHeader &from,
                     const BlockHeader &to,
                     uint8_t base) {
  const Hash256 to_hash = hash_header(to);
  if (from.height == to.height + 1 && from.prev_hash == to_hash) {
    return true;
  }
  return leap_target(from.height, base) == to.height && from.leap_hash == to_hash;
}

bool verify_path(const BlockHeader &target,
                 const BlockHeader &known_head,
                 const std::vector<ProofStep> &proof,
                 uint8_t base,
                 uint8_t difficulty_bits,
                 bool require_pow,
                 size_t *pow_blocks) {
  std::vector<BlockHeader> path;
  path.reserve(proof.size() + 2);
  path.push_back(known_head);
  for (const ProofStep &step : proof) {
    if (step.height != step.header.height) {
      return false;
    }
    path.push_back(step.header);
  }
  path.push_back(target);

  if (pow_blocks) {
    *pow_blocks = 0;
  }

  for (size_t i = 0; i + 1 < path.size(); ++i) {
    if (path[i].height <= path[i + 1].height) {
      return false;
    }
    if (!header_links_to(path[i], path[i + 1], base)) {
      return false;
    }
    if (require_pow && !has_leading_zero_bits(hash_header(path[i]), difficulty_bits)) {
      return false;
    }
    if (pow_blocks) {
      ++(*pow_blocks);
    }
  }
  return true;
}

}  // namespace

Hash256 sha256(const uint8_t *data, size_t len) {
  uint32_t state[8];
  std::memcpy(state, kSha256Init, sizeof(state));

  const uint64_t bit_len = uint64_t(len) * 8u;
  const size_t padded_len = ((len + 9u + 63u) / 64u) * 64u;
  std::vector<uint8_t> msg(padded_len, 0);
  if (len > 0) {
    std::memcpy(msg.data(), data, len);
  }
  msg[len] = 0x80u;
  for (int i = 0; i < 8; ++i) {
    msg[padded_len - 1u - size_t(i)] = uint8_t(bit_len >> (8u * i));
  }

  for (size_t offset = 0; offset < padded_len; offset += 64u) {
    uint32_t w[64];
    for (size_t i = 0; i < 16; ++i) {
      w[i] = load_be32(msg.data() + offset + i * 4u);
    }
    for (size_t i = 16; i < 64; ++i) {
      const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3u);
      const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10u);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
    for (size_t i = 0; i < 64; ++i) {
      const uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
      const uint32_t ch = (e & f) ^ ((~e) & g);
      const uint32_t temp1 = h + s1 + ch + kSha256K[i] + w[i];
      const uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
      const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
      const uint32_t temp2 = s0 + maj;
      h = g;
      g = f;
      f = e;
      e = d + temp1;
      d = c;
      c = b;
      b = a;
      a = temp1 + temp2;
    }

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
    state[5] += f;
    state[6] += g;
    state[7] += h;
  }

  Hash256 out{};
  for (size_t i = 0; i < 8; ++i) {
    store_be32(out.data() + i * 4u, state[i]);
  }
  return out;
}

Hash256 sha256(const std::string &text) {
  return sha256(reinterpret_cast<const uint8_t *>(text.data()), text.size());
}

std::string to_hex(const Hash256 &hash, size_t prefix_bytes) {
  static constexpr char kHex[] = "0123456789abcdef";
  prefix_bytes = std::min(prefix_bytes, hash.size());
  std::string out;
  out.reserve(prefix_bytes * 2u);
  for (size_t i = 0; i < prefix_bytes; ++i) {
    out.push_back(kHex[hash[i] >> 4u]);
    out.push_back(kHex[hash[i] & 0x0fu]);
  }
  return out;
}

Hash256 hash_header(const BlockHeader &header) {
  std::vector<uint8_t> bytes;
  bytes.reserve(4u + 32u + 32u + 32u + 4u);
  put_u32_le(bytes, header.height);
  put_hash(bytes, header.prev_hash);
  put_hash(bytes, header.leap_hash);
  put_hash(bytes, header.data_hash);
  put_u32_le(bytes, header.nonce);
  return sha256(bytes.data(), bytes.size());
}

uint64_t pow_u64(uint8_t base, uint8_t exp) {
  uint64_t result = 1;
  for (uint8_t i = 0; i < exp; ++i) {
    if (base != 0 && result > std::numeric_limits<uint64_t>::max() / base) {
      return std::numeric_limits<uint64_t>::max();
    }
    result *= base;
  }
  return result;
}

uint64_t leap_width(uint32_t height, uint8_t base) {
  if (height == 0 || base < 2) {
    return 1;
  }
  const uint8_t exp = (height % base) == 0 ? base : uint8_t(height % base);
  return pow_u64(base, exp);
}

uint32_t leap_target(uint32_t height, uint8_t base) {
  const uint64_t width = leap_width(height, base);
  return width >= height ? 0u : uint32_t(height - width);
}

bool has_leading_zero_bits(const Hash256 &hash, uint8_t bits) {
  uint8_t remaining = bits;
  for (uint8_t byte : hash) {
    if (remaining >= 8) {
      if (byte != 0) {
        return false;
      }
      remaining -= 8;
      continue;
    }
    if (remaining == 0) {
      return true;
    }
    return (byte >> (8u - remaining)) == 0;
  }
  return true;
}

BlockHeader make_genesis(const std::string &data) {
  BlockHeader block;
  block.height = 0;
  block.data_hash = sha256(data);
  return block;
}

BlockHeader make_next_block(const std::vector<BlockHeader> &chain,
                            const std::string &data,
                            uint8_t base,
                            uint8_t difficulty_bits) {
  BlockHeader block;
  block.height = uint32_t(chain.size());
  block.prev_hash = hash_header(chain.back());
  block.leap_hash = hash_header(chain[leap_target(block.height, base)]);
  block.data_hash = sha256(data);
  while (!has_leading_zero_bits(hash_header(block), difficulty_bits)) {
    ++block.nonce;
  }
  return block;
}

std::vector<BlockHeader> build_demo_chain(size_t count,
                                          uint8_t base,
                                          uint8_t difficulty_bits) {
  std::vector<BlockHeader> chain;
  chain.reserve(count);
  chain.push_back(make_genesis("leapchain-genesis"));
  for (size_t i = 1; i < count; ++i) {
    chain.push_back(make_next_block(chain, "firmware-hash-" + std::to_string(i),
                                    base, difficulty_bits));
  }
  return chain;
}

std::vector<uint32_t> infix_indices(uint32_t head_height,
                                    uint32_t target_height,
                                    uint8_t base) {
  const auto path = path_with_endpoints(head_height, target_height, base, 0);
  if (path.size() <= 2) {
    return {};
  }
  return std::vector<uint32_t>(path.begin() + 1, path.end() - 1);
}

std::vector<uint32_t> suffix_indices(uint32_t head_height,
                                     uint32_t target_height,
                                     uint8_t base,
                                     size_t min_pow_blocks) {
  const auto path = path_with_endpoints(head_height, target_height, base, min_pow_blocks);
  if (path.size() <= 2) {
    return {};
  }
  return std::vector<uint32_t>(path.begin() + 1, path.end() - 1);
}

std::vector<ProofStep> make_proof(const std::vector<BlockHeader> &chain,
                                  const std::vector<uint32_t> &middle_indices) {
  std::vector<ProofStep> proof;
  proof.reserve(middle_indices.size());
  for (uint32_t idx : middle_indices) {
    if (idx < chain.size()) {
      ProofStep step;
      step.height = idx;
      step.header = chain[idx];
      proof.push_back(step);
    }
  }
  return proof;
}

bool verify_inclusion(const BlockHeader &target,
                      const BlockHeader &known_head,
                      const std::vector<ProofStep> &proof,
                      const std::string &target_data,
                      uint8_t base) {
  if (target.data_hash != sha256(target_data)) {
    return false;
  }
  return verify_path(target, known_head, proof, base, 0, false, nullptr);
}

bool verify_pow_suffix(const BlockHeader &target,
                       const BlockHeader &known_head,
                       const std::vector<ProofStep> &proof,
                       uint8_t base,
                       uint8_t difficulty_bits,
                       size_t min_pow_blocks) {
  size_t pow_blocks = 0;
  if (!verify_path(target, known_head, proof, base, difficulty_bits, true, &pow_blocks)) {
    return false;
  }
  return pow_blocks >= min_pow_blocks;
}

}  // namespace leapchain
