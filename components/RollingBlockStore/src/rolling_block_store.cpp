#include "rolling_block_store.hpp"

#include <cstdio>
#include <cstring>

#include "esp_heap_caps.h"
#include "esp_littlefs.h"
#include "esp_log.h"
#include "esp_system.h"

namespace {

constexpr const char *kTag = "block_store";
constexpr const char *kBasePath = "/chain";
constexpr const char *kMetaPath = "/chain/meta.bin";
constexpr uint32_t kRecordMagic = 0x4c434231;
constexpr uint32_t kRecordVersion = 1;

struct FileRecordHeader {
  uint32_t magic = kRecordMagic;
  uint32_t version = kRecordVersion;
  uint32_t body_len = 0;
  leapchain::BlockHeader block;
};

}  // namespace

RollingBlockStore::RollingBlockStore(size_t capacity, size_t psram_batch)
    : capacity_(capacity), psram_batch_(psram_batch) {
  pending_.reserve(psram_batch_);
}

esp_err_t RollingBlockStore::begin() {
  esp_vfs_littlefs_conf_t conf = {};
  conf.base_path = kBasePath;
  conf.partition_label = "storage";
  conf.format_if_mount_failed = true;
  conf.dont_mount = false;

  esp_err_t err = esp_vfs_littlefs_register(&conf);
  if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
    ESP_LOGE(kTag, "littlefs mount failed: %s", esp_err_to_name(err));
    return err;
  }

  err = load_meta();
  if (err == ESP_ERR_NOT_FOUND) {
    latest_height_ = 0;
    persisted_count_ = 0;
    return save_meta();
  }
  return err;
}

esp_err_t RollingBlockStore::append(const StoredBlock &block) {
  pending_.push_back(block);
  latest_height_ = block.header.height;
  if (pending_.size() >= psram_batch_) {
    return flush();
  }
  return ESP_OK;
}

esp_err_t RollingBlockStore::flush() {
  for (const StoredBlock &block : pending_) {
    esp_err_t err = write_block(block);
    if (err != ESP_OK) {
      return err;
    }
    latest_height_ = block.header.height;
    if (persisted_count_ < capacity_) {
      ++persisted_count_;
    }
  }
  pending_.clear();
  return save_meta();
}

esp_err_t RollingBlockStore::load_latest(StoredBlock *out) const {
  if (!out || (persisted_count_ == 0 && pending_.empty())) {
    return ESP_ERR_NOT_FOUND;
  }
  if (!pending_.empty()) {
    *out = pending_.back();
    return ESP_OK;
  }
  return load_by_height(latest_height_, out);
}

esp_err_t RollingBlockStore::load_by_height(uint32_t height, StoredBlock *out) const {
  if (!out) {
    return ESP_ERR_INVALID_ARG;
  }
  for (auto it = pending_.rbegin(); it != pending_.rend(); ++it) {
    if (it->header.height == height) {
      *out = *it;
      return ESP_OK;
    }
  }
  if (persisted_count_ == 0 || height + capacity_ <= latest_height_) {
    return ESP_ERR_NOT_FOUND;
  }
  return read_block_file(block_path(height), out);
}

std::string RollingBlockStore::block_path(uint32_t height) const {
  char path[64];
  const uint32_t slot = capacity_ == 0 ? 0 : height % capacity_;
  std::snprintf(path, sizeof(path), "%s/block_%04u.bin", kBasePath, unsigned(slot));
  return path;
}

esp_err_t RollingBlockStore::save_meta() const {
  Meta meta;
  meta.capacity = static_cast<uint32_t>(capacity_);
  meta.latest_height = latest_height_;
  meta.persisted_count = static_cast<uint32_t>(persisted_count_);

  FILE *fp = std::fopen(kMetaPath, "wb");
  if (!fp) {
    return ESP_FAIL;
  }
  const size_t written = std::fwrite(&meta, 1, sizeof(meta), fp);
  std::fclose(fp);
  return written == sizeof(meta) ? ESP_OK : ESP_FAIL;
}

esp_err_t RollingBlockStore::load_meta() {
  FILE *fp = std::fopen(kMetaPath, "rb");
  if (!fp) {
    return ESP_ERR_NOT_FOUND;
  }
  Meta meta;
  const size_t read = std::fread(&meta, 1, sizeof(meta), fp);
  std::fclose(fp);
  if (read != sizeof(meta) || meta.magic != 0x4c434d31 || meta.version != 1) {
    return ESP_ERR_INVALID_CRC;
  }
  latest_height_ = meta.latest_height;
  persisted_count_ = meta.persisted_count;
  if (meta.capacity != capacity_) {
    ESP_LOGW(kTag, "capacity changed from %u to %u; old ring slots may be reused",
             unsigned(meta.capacity), unsigned(capacity_));
  }
  return ESP_OK;
}

esp_err_t RollingBlockStore::write_block(const StoredBlock &block) {
  FileRecordHeader header;
  header.body_len = static_cast<uint32_t>(block.body.size());
  header.block = block.header;

  const std::string path = block_path(block.header.height);
  FILE *fp = std::fopen(path.c_str(), "wb");
  if (!fp) {
    return ESP_FAIL;
  }
  bool ok = std::fwrite(&header, 1, sizeof(header), fp) == sizeof(header);
  if (ok && !block.body.empty()) {
    ok = std::fwrite(block.body.data(), 1, block.body.size(), fp) == block.body.size();
  }
  std::fclose(fp);
  return ok ? ESP_OK : ESP_FAIL;
}

esp_err_t RollingBlockStore::read_block_file(const std::string &path, StoredBlock *out) const {
  FILE *fp = std::fopen(path.c_str(), "rb");
  if (!fp) {
    return ESP_ERR_NOT_FOUND;
  }

  FileRecordHeader header;
  const size_t read = std::fread(&header, 1, sizeof(header), fp);
  if (read != sizeof(header) || header.magic != kRecordMagic || header.version != kRecordVersion) {
    std::fclose(fp);
    return ESP_ERR_INVALID_CRC;
  }

  char *body = static_cast<char *>(heap_caps_malloc(header.body_len + 1, MALLOC_CAP_SPIRAM));
  if (!body) {
    body = static_cast<char *>(heap_caps_malloc(header.body_len + 1, MALLOC_CAP_8BIT));
  }
  if (!body) {
    std::fclose(fp);
    return ESP_ERR_NO_MEM;
  }

  const size_t body_read = std::fread(body, 1, header.body_len, fp);
  std::fclose(fp);
  if (body_read != header.body_len) {
    heap_caps_free(body);
    return ESP_FAIL;
  }
  body[header.body_len] = '\0';
  out->header = header.block;
  out->body.assign(body, header.body_len);
  heap_caps_free(body);
  return ESP_OK;
}
