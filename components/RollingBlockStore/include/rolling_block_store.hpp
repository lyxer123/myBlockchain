#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "esp_err.h"
#include "leapchain.h"

struct StoredBlock {
  leapchain::BlockHeader header;
  std::string body;
};

class RollingBlockStore {
 public:
  RollingBlockStore(size_t capacity, size_t psram_batch);

  esp_err_t begin();
  esp_err_t append(const StoredBlock &block);
  esp_err_t flush();
  esp_err_t load_latest(StoredBlock *out) const;
  esp_err_t load_by_height(uint32_t height, StoredBlock *out) const;

  size_t capacity() const { return capacity_; }
  size_t persisted_count() const { return persisted_count_; }
  size_t pending_count() const { return pending_.size(); }
  uint32_t latest_height() const { return latest_height_; }

 private:
  struct Meta {
    uint32_t magic = 0x4c434d31;
    uint32_t version = 1;
    uint32_t capacity = 0;
    uint32_t latest_height = 0;
    uint32_t persisted_count = 0;
  };

  std::string block_path(uint32_t height) const;
  esp_err_t save_meta() const;
  esp_err_t load_meta();
  esp_err_t write_block(const StoredBlock &block);
  esp_err_t read_block_file(const std::string &path, StoredBlock *out) const;

  size_t capacity_ = 0;
  size_t psram_batch_ = 0;
  uint32_t latest_height_ = 0;
  size_t persisted_count_ = 0;
  std::vector<StoredBlock> pending_;
};
