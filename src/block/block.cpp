#include "../../include/block/block.h"
#include <sys/types.h>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include "../../include/block/block_iterator.h"

namespace tiny_lsm {
Block::Block(size_t capacity) : capacity(capacity) {}

std::vector<uint8_t> Block::encode() {
  // TODO Lab 3.1 编码单个类实例形成一段字节数组
  // 1. Reserve space for the final byte vector.
  // The total size is the size of the data, plus the size of all offsets in bytes,
  // plus the size of the 'num_of_elements' field.
  std::vector<uint8_t> encoded_block;
  encoded_block.reserve(data.size() * sizeof(uint8_t) + offsets.size() * sizeof(uint16_t) + sizeof(uint16_t));

  // 2. Copy the Data Section.
  // The `data` member already contains all entries in their serialized format.
  encoded_block.insert(encoded_block.end(), data.begin(), data.end());

  // 3. Encode and append the Offset Section.
  // Each offset is a uint16_t, which we serialize into 2 bytes in big-endian order.
  for (const uint16_t offset : offsets) {
    encoded_block.push_back(static_cast<uint8_t>(offset & 0xFF));  // LSB
    encoded_block.push_back(static_cast<uint8_t>(offset >> 8));    // MSB
  }

  // 4. Encode and append the number of elements (Extra Section).
  // This is the size of the offsets vector, stored as a uint16_t.
  uint16_t num_elements = static_cast<uint16_t>(offsets.size());
  encoded_block.push_back(static_cast<uint8_t>(num_elements & 0xFF));  // LSB
  encoded_block.push_back(static_cast<uint8_t>(num_elements >> 8));    // MSB

  return encoded_block;
}

std::shared_ptr<Block> Block::decode(const std::vector<uint8_t>& encoded, bool with_hash) {
  // TODO Lab 3.1 解码字节数组形成类实例
  // 有哈希则会在后面附加4字节的哈希值
  if (encoded.size() < sizeof(uint16_t) + (with_hash ? 4 : 0)) {
    throw std::runtime_error("Encoded data too small to contain num_of_elements");
  }
  // 哈希校验
  if (with_hash) {
    size_t hash_pos = encoded.size() - 4;
    uint32_t stored_hash;
    memcpy(&stored_hash, encoded.data() + hash_pos, sizeof(uint32_t));
    uint32_t computed_hash = compute_hash(&encoded[0], hash_pos);
    if (stored_hash != computed_hash) {
      throw std::runtime_error("Hash mismatch: data may be corrupted");
    }
  }
  size_t num_elements_pos = encoded.size() - (with_hash ? 6 : 2);
  uint16_t num_elements =
      (static_cast<uint16_t>(encoded[num_elements_pos])) | (static_cast<uint16_t>(encoded[num_elements_pos + 1]) << 8);
  size_t offsets_size = num_elements * sizeof(uint16_t);
  size_t required_size = sizeof(uint16_t) + num_elements * sizeof(uint16_t);
  if (encoded.size() < required_size) {
    throw std::runtime_error("Invalid encoded data size");
  }
  size_t offsets_start = num_elements_pos - offsets_size;
  size_t data_size = offsets_start;
  std::vector<uint8_t> data_section(encoded.begin(), encoded.begin() + data_size);
  std::vector<uint16_t> offsets_section;
  offsets_section.reserve(num_elements);
  for (size_t i = 0; i < num_elements; ++i) {
    size_t offset_pos = offsets_start + i * sizeof(uint16_t);
    uint16_t offset =
        (static_cast<uint16_t>(encoded[offset_pos])) | static_cast<uint16_t>(encoded[offset_pos + 1] << 8);
    offsets_section.push_back(offset);
  }
  std::shared_ptr<Block> block = std::make_shared<Block>(data_size + offsets_size + sizeof(uint16_t));
  block->data = std::move(data_section);
  block->offsets = std::move(offsets_section);
  return block;
}

std::string Block::get_first_key() {
  if (data.empty() || offsets.empty()) {
    return "";
  }

  // 读取第一个key的长度（前2字节）
  uint16_t key_len;
  memcpy(&key_len, data.data(), sizeof(uint16_t));

  // 读取key
  std::string key(reinterpret_cast<char*>(data.data() + sizeof(uint16_t)), key_len);
  return key;
}

size_t Block::get_offset_at(size_t idx) const {
  if (idx > offsets.size()) {
    throw std::runtime_error("idx out of offsets range");
  }
  return offsets[idx];
}

bool Block::add_entry(const std::string& key, const std::string& value, uint64_t tranc_id, bool force_write) {
  // TODO Lab 3.1 添加一个键值对到block中
  // ? 返回值说明：
  // ? true: 成功添加
  // ? false: block已满, 拒绝此次添加
  // 1. 计算新entry的大小
  size_t entry_size = sizeof(uint16_t) + key.size() + sizeof(uint16_t) + value.size() + sizeof(uint64_t);
  size_t new_data_size = data.size() + entry_size;
  size_t new_offsets_size = (offsets.size() + 1) * sizeof(uint16_t);
  size_t new_total_size = new_data_size + new_offsets_size + sizeof(uint16_t);
  // 2. 检查是否有足够的空间
  if (new_total_size > capacity && !force_write && !is_empty()) {
    return false;  // Not enough space
  }
  // 3. 添加entry到data
  size_t offset = data.size();
  // key length
  uint16_t key_len = static_cast<uint16_t>(key.size());
  data.insert(data.end(), reinterpret_cast<uint8_t*>(&key_len),
              reinterpret_cast<uint8_t*>(&key_len) + sizeof(uint16_t));
  // key
  data.insert(data.end(), key.begin(), key.end());
  // value length
  uint16_t val_len = static_cast<uint16_t>(value.size());
  data.insert(data.end(), reinterpret_cast<uint8_t*>(&val_len),
              reinterpret_cast<uint8_t*>(&val_len) + sizeof(uint16_t));
  // value
  data.insert(data.end(), value.begin(), value.end());
  // tranc_id
  data.insert(data.end(), reinterpret_cast<uint8_t*>(&tranc_id),
              reinterpret_cast<uint8_t*>(&tranc_id) + sizeof(uint64_t));
  // 4. 添加offset
  offsets.push_back(static_cast<uint16_t>(offset));
  return true;
}

// 从指定偏移量获取entry的key
std::string Block::get_key_at(size_t offset) const {
  // TODO Lab 3.1 从指定偏移量获取entry的key
  if (offset + sizeof(uint16_t) > data.size()) {
    throw std::runtime_error("Offset out of range when reading key length");
  }
  uint16_t key_len;
  memcpy(&key_len, data.data() + offset, sizeof(uint16_t));
  if (offset + sizeof(uint16_t) + key_len > data.size()) {
    throw std::runtime_error("Offset out of range when reading key");
  }
  std::string key(reinterpret_cast<const char*>(data.data() + offset + sizeof(uint16_t)), key_len);
  return key;
}

// 从指定偏移量获取entry的value
std::string Block::get_value_at(size_t offset) const {
  // TODO Lab 3.1 从指定偏移量获取entry的value
  if (offset + sizeof(uint16_t) > data.size()) {
    throw std::runtime_error("Offset out of range when reading value length");
  }
  uint16_t key_len;
  memcpy(&key_len, data.data() + offset, sizeof(uint16_t));
  if (offset + sizeof(uint16_t) + key_len > data.size()) {
    throw std::runtime_error("Offset out of range when reading value");
  }
  std::string key(reinterpret_cast<const char*>(data.data() + offset + sizeof(uint16_t)), key_len);
  size_t val_offset = offset + sizeof(uint16_t) + key_len;
  if (val_offset + sizeof(uint16_t) > data.size()) {
    throw std::runtime_error("Offset out of range when reading value length");
  }
  uint16_t val_len;
  memcpy(&val_len, data.data() + val_offset, sizeof(uint16_t));
  if (val_offset + sizeof(uint16_t) + val_len > data.size()) {
    throw std::runtime_error("Offset out of range when reading value");
  }
  std::string value(reinterpret_cast<const char*>(data.data() + val_offset + sizeof(uint16_t)), val_len);
  return value;
}

uint64_t Block::get_tranc_id_at(size_t offset) const {
  // TODO Lab 3.1 从指定偏移量获取entry的tranc_id
  // ? 你不需要理解tranc_id的具体含义, 直接返回即可
  if (offset + sizeof(uint16_t) > data.size()) {
    throw std::runtime_error("Offset out of range when reading value length for tranc_id");
  }
  uint16_t key_len;
  memcpy(&key_len, data.data() + offset, sizeof(uint16_t));
  if (offset + sizeof(uint16_t) + key_len + sizeof(uint16_t) > data.size()) {
    throw std::runtime_error("Offset out of range when reading tranc_id");
  }
  size_t val_offset = offset + sizeof(uint16_t) + key_len;
  uint16_t val_len;
  memcpy(&val_len, data.data() + val_offset, sizeof(uint16_t));
  if (val_offset + sizeof(uint16_t) + val_len + sizeof(uint64_t) > data.size()) {
    throw std::runtime_error("Offset out of range when reading tranc_id");
  }
  size_t tranc_id_offset = val_offset + sizeof(uint16_t) + val_len;
  uint64_t tranc_id;
  memcpy(&tranc_id, data.data() + tranc_id_offset, sizeof(uint64_t));
  return tranc_id;
}

// 比较指定偏移量处的key与目标key
int Block::compare_key_at(size_t offset, const std::string& target) const {
  std::string key = get_key_at(offset);
  return key.compare(target);
}

// 相同的key连续分布, 且相同的key的事务id从大到小排布
// 这里的逻辑是找到最接近 tranc_id 的键值对的索引位置
int Block::adjust_idx_by_tranc_id(size_t idx, uint64_t tranc_id) {
  // TODO Lab3.1 不需要在Lab3.1中实现, 只是进行标记,
  if (idx >= offsets.size()) {
    return -1;  // 索引超出范围
  }

  auto target_key = get_key_at(offsets[idx]);

  if (tranc_id != 0) {
    auto cur_tranc_id = get_tranc_id_at(offsets[idx]);

    if (cur_tranc_id <= tranc_id) {
      // 当前记录可见，向前查找更接近的目标
      size_t prev_idx = idx;
      while (prev_idx > 0 && is_same_key(prev_idx - 1, target_key)) {
        prev_idx--;
        auto new_tranc_id = get_tranc_id_at(offsets[prev_idx]);
        if (new_tranc_id > tranc_id) {
          return prev_idx + 1;  // 更新的记录不可见
        }
      }
      return prev_idx;
    } else {
      // 当前记录不可见，向后查找
      size_t next_idx = idx + 1;
      while (next_idx < offsets.size() && is_same_key(next_idx, target_key)) {
        auto new_tranc_id = get_tranc_id_at(offsets[next_idx]);
        if (new_tranc_id <= tranc_id) {
          return next_idx;  // 找到可见记录
        }
        next_idx++;
      }
      return -1;  // 没有找到满足条件的记录
    }
  } else {
    // 没有开启事务的话, 直接选择最大的事务id的记录返回
    size_t prev_idx = idx;
    while (prev_idx > 0 && is_same_key(prev_idx - 1, target_key)) {
      prev_idx--;
    }
    return prev_idx;
  }
}

bool Block::is_same_key(size_t idx, const std::string& target_key) const {
  if (idx >= offsets.size()) {
    return false;  // 索引超出范围
  }
  return get_key_at(offsets[idx]) == target_key;
}

// 使用二分查找获取value
// 要求在插入数据时有序插入
std::optional<std::string> Block::get_value_binary(const std::string& key, uint64_t tranc_id) {
  auto idx = get_idx_binary(key, tranc_id);
  if (!idx.has_value()) {
    return std::nullopt;
  }

  return get_value_at(offsets[*idx]);
}

std::optional<size_t> Block::get_idx_binary(const std::string& key, uint64_t tranc_id) {
  // TODO Lab 3.1 使用二分查找获取key对应的索引
  size_t left = 0;
  size_t right = offsets.size();
  while (left < right) {
    size_t mid = left + (right - left) / 2;
    int cmp = compare_key_at(offsets[mid], key);
    if (cmp == 0) {
      // 找到匹配的key, 但可能有多个相同key, 需要调整到合适的tranc_id
      int adjusted_idx = adjust_idx_by_tranc_id(mid, tranc_id);
      if (adjusted_idx != -1) {
        return adjusted_idx;
      } else {
        return mid;
      }
    } else if (cmp < 0) {
      left = mid + 1;
    } else {
      right = mid;
    }
  }
  return std::nullopt;
}

std::optional<std::pair<std::shared_ptr<BlockIterator>, std::shared_ptr<BlockIterator>>> Block::iters_preffix(
    uint64_t tranc_id, const std::string& preffix) {
  // TODO Lab 3.3 获取前缀匹配的区间迭代器
  auto result = get_monotony_predicate_iters(tranc_id, [&preffix](const std::string& key) {
    if (key < preffix) {
      return 1;
    }
    if (key.compare(0, preffix.size(), preffix) == 0) {
      return 0;
    }
    return -1;
  });
  if (result.has_value()) {
    return result;
  }
  return std::nullopt;
}

// 返回第一个满足谓词的位置和最后一个满足谓词的位置
// 如果不存在, 范围nullptr
// 谓词作用于key, 且保证满足谓词的结果只在一段连续的区间内, 例如前缀匹配的谓词
// 返回的区间是闭区间, 开区间需要手动对返回值自增
// predicate返回值:
//   0: 满足谓词
//   >0: 不满足谓词, 需要向右移动
//   <0: 不满足谓词, 需要向左移动
std::optional<std::pair<std::shared_ptr<BlockIterator>, std::shared_ptr<BlockIterator>>>
Block::get_monotony_predicate_iters(uint64_t tranc_id, std::function<int(const std::string&)> predicate) {
  // TODO: Lab 3.3 使用二分查找获取满足谓词的区间迭代器
  size_t left = 0;
  size_t right = offsets.size();
  // 找到第一个满足谓词的位置
  while (left < right) {
    size_t mid = left + (right - left) / 2;
    std::string key = get_key_at(offsets[mid]);
    int pred_result = predicate(key);
    if (pred_result <= 0) {
      right = mid;
    } else {
      left = mid + 1;
    }
  }
  size_t start = left;
  left = 0;
  right = offsets.size();
  // 找到最后一个满足谓词的位置的下一个位置
  while (left < right) {
    size_t mid = left + (right - left) / 2;
    std::string key = get_key_at(offsets[mid]);
    int pred_result = predicate(key);
    if (pred_result < 0) {
      right = mid;
    } else {
      left = mid + 1;
    }
  }
  size_t end = left;
  if (start >= end) {
    return std::nullopt;
  }
  auto it_begin = std::make_shared<BlockIterator>(shared_from_this(), start, tranc_id);
  auto it_end = std::make_shared<BlockIterator>(shared_from_this(), end, tranc_id);
  return std::make_optional(std::make_pair(it_begin, it_end));
}

Block::Entry Block::get_entry_at(size_t offset) const {
  Entry entry;
  entry.key = get_key_at(offset);
  entry.value = get_value_at(offset);
  entry.tranc_id = get_tranc_id_at(offset);
  return entry;
}

size_t Block::size() const {
  return offsets.size();
}

size_t Block::cur_size() const {
  return data.size() + offsets.size() * sizeof(uint16_t) + sizeof(uint16_t);
}

bool Block::is_empty() const {
  return offsets.empty();
}

BlockIterator Block::begin(uint64_t tranc_id) {
  // TODO Lab 3.2 获取begin迭代器
  return BlockIterator(shared_from_this(), 0, tranc_id);
}

BlockIterator Block::end() {
  // TODO Lab 3.2 获取end迭代器
  return BlockIterator(shared_from_this(), offsets.size(), 0);
}

// use std::hash
uint32_t Block::compute_hash(const uint8_t* data, size_t len) {
  std::hash<std::string_view> hasher;
  return static_cast<uint32_t>(hasher(std::string_view(reinterpret_cast<const char*>(data), len)));
}
}  // namespace tiny_lsm