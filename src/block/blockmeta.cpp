#include "../../include/block/blockmeta.h"
#include <cstring>
#include <functional>
#include <stdexcept>

namespace tiny_lsm {
BlockMeta::BlockMeta() : offset(0), first_key(""), last_key("") {}

BlockMeta::BlockMeta(size_t offset, const std::string& first_key, const std::string& last_key)
    : offset(offset), first_key(first_key), last_key(last_key) {}
// offset(4B) + first_key_len(2B) + first_key + last_key_len(2B) + last_key
void BlockMeta::encode_meta_to_slice(std::vector<BlockMeta>& meta_entries, std::vector<uint8_t>& metadata) {
  // TODO: Lab 3.4 将内存中所有`Block`的元数据编码为二进制字节数组
  // ? 输入输出都由参数中的引用给定, 你不需要自己创建`vector`
  metadata.clear();
  // 元素个数
  uint32_t num_elements = static_cast<uint32_t>(meta_entries.size());
  metadata.push_back(static_cast<uint8_t>(num_elements & 0xFF));
  metadata.push_back(static_cast<uint8_t>((num_elements >> 8) & 0xFF));
  metadata.push_back(static_cast<uint8_t>((num_elements >> 16) & 0xFF));
  metadata.push_back(static_cast<uint8_t>((num_elements >> 24) & 0xFF));

  for (const auto& meta : meta_entries) {
    // 1. 编码 offset (4 bytes)
    metadata.push_back(static_cast<uint8_t>(meta.offset & 0xFF));
    metadata.push_back(static_cast<uint8_t>((meta.offset >> 8) & 0xFF));
    metadata.push_back(static_cast<uint8_t>((meta.offset >> 16) & 0xFF));
    metadata.push_back(static_cast<uint8_t>((meta.offset >> 24) & 0xFF));
    // 2. 编码 first_key_len (2 bytes)
    uint16_t first_key_len = static_cast<uint16_t>(meta.first_key.size());
    metadata.push_back(static_cast<uint8_t>(first_key_len & 0xFF));
    metadata.push_back(static_cast<uint8_t>((first_key_len >> 8) & 0xFF));
    // 3. 编码 first_key (first_key_len bytes)
    metadata.insert(metadata.end(), meta.first_key.begin(), meta.first_key.end());
    // 4. 编码 last_key_len (2 bytes)
    uint16_t last_key_len = static_cast<uint16_t>(meta.last_key.size());
    metadata.push_back(static_cast<uint8_t>(last_key_len & 0xFF));
    metadata.push_back(static_cast<uint8_t>((last_key_len >> 8) & 0xFF));
    // 5. 编码 last_key (last_key_len bytes)
    metadata.insert(metadata.end(), meta.last_key.begin(), meta.last_key.end());
  }

  // 计算并附加哈希值 (4 bytes)
  std::hash<std::string_view> hasher;
  uint32_t hash_value =
      static_cast<uint32_t>(hasher(std::string_view(reinterpret_cast<const char*>(metadata.data()), metadata.size())));
  metadata.push_back(static_cast<uint8_t>(hash_value & 0xFF));
  metadata.push_back(static_cast<uint8_t>((hash_value >> 8) & 0xFF));
  metadata.push_back(static_cast<uint8_t>((hash_value >> 16) & 0xFF));
  metadata.push_back(static_cast<uint8_t>((hash_value >> 24) & 0xFF));
}

std::vector<BlockMeta> BlockMeta::decode_meta_from_slice(const std::vector<uint8_t>& metadata) {
  // TODO: Lab 3.4 将二进制字节数组解码为内存中的`Block`元数据
  std::vector<BlockMeta> metas;
  if (metadata.size() < 4 + 4) {  // 最少需要4字节的num_elements和4字节的hash
    throw std::runtime_error("Metadata too small to contain num_elements and hash");
  }
  // 元素个数
  uint32_t num_elements = (static_cast<uint32_t>(metadata[0])) | (static_cast<uint32_t>(metadata[1]) << 8) |
                          (static_cast<uint32_t>(metadata[2]) << 16) | (static_cast<uint32_t>(metadata[3]) << 24);
  size_t pos = 4;
  for (uint32_t i = 0; i < num_elements; ++i) {
    if (pos + 4 + 2 > metadata.size()) {
      throw std::runtime_error("Metadata too small to contain BlockMeta offset and first_key_len");
    }
    // 1. 解码 offset (4 bytes)
    size_t offset = (static_cast<size_t>(metadata[pos])) | (static_cast<size_t>(metadata[pos + 1]) << 8) |
                    (static_cast<size_t>(metadata[pos + 2]) << 16) | (static_cast<size_t>(metadata[pos + 3]) << 24);
    pos += 4;
    // 2. 解码 first_key_len (2 bytes)
    uint16_t first_key_len = (static_cast<uint16_t>(metadata[pos])) | (static_cast<uint16_t>(metadata[pos + 1]) << 8);
    pos += 2;
    if (pos + first_key_len + 2 > metadata.size()) {
      throw std::runtime_error("Metadata too small to contain first_key and last_key_len");
    }
    // 3. 解码 first_key (first_key_len bytes)
    std::string first_key(reinterpret_cast<const char*>(metadata.data() + pos), first_key_len);
    pos += first_key_len;
    // 4. 解码 last_key_len (2 bytes)
    uint16_t last_key_len = (static_cast<uint16_t>(metadata[pos])) | (static_cast<uint16_t>(metadata[pos + 1]) << 8);
    pos += 2;
    if (pos + last_key_len > metadata.size()) {
      throw std::runtime_error("Metadata too small to contain last_key");
    }
    // 5. 解码 last_key (last_key_len bytes)
    std::string last_key(reinterpret_cast<const char*>(metadata.data() + pos), last_key_len);
    pos += last_key_len;

    metas.emplace_back(offset, first_key, last_key);
  }
  // 验证哈希值
  if (pos + 4 != metadata.size()) {
    throw std::runtime_error("Metadata size does not match expected size with hash");
  }
  uint32_t stored_hash = (static_cast<uint32_t>(metadata[pos])) | (static_cast<uint32_t>(metadata[pos + 1]) << 8) |
                         (static_cast<uint32_t>(metadata[pos + 2]) << 16) |
                         (static_cast<uint32_t>(metadata[pos + 3]) << 24);
  std::hash<std::string_view> hasher;
  uint32_t computed_hash =
      static_cast<uint32_t>(hasher(std::string_view(reinterpret_cast<const char*>(metadata.data()), pos)));
  if (stored_hash != computed_hash) {
    throw std::runtime_error("Hash mismatch: metadata may be corrupted");
  }
  return metas;
}
}  // namespace tiny_lsm