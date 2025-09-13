#include "../../include/block/block_iterator.h"
#include <cstdint>
#include <memory>
#include <stdexcept>
#include "../../include/block/block.h"

class Block;

namespace tiny_lsm {
BlockIterator::BlockIterator(std::shared_ptr<Block> b, size_t index, uint64_t tranc_id)
    : block(b), current_index(index), tranc_id_(tranc_id), cached_value(std::nullopt) {
  skip_by_tranc_id();
}

BlockIterator::BlockIterator(std::shared_ptr<Block> b, const std::string& key, uint64_t tranc_id)
    : block(b), tranc_id_(tranc_id), cached_value(std::nullopt) {
  // 使用 Block 的查找函数定位到 key 的位置
  auto idx = block->get_idx_binary(key, tranc_id);
  if (idx.has_value()) {
    current_index = idx.value();
  } else {
    // 如果没找到，定位到 end
    current_index = block->offsets.size();
  }
  skip_by_tranc_id();
}

// BlockIterator::BlockIterator(std::shared_ptr<Block> b, uint64_t tranc_id)
//     : block(b), current_index(0), tranc_id_(tranc_id),
//       cached_value(std::nullopt) {
//   skip_by_tranc_id();
// }

BlockIterator::pointer BlockIterator::operator->() const {
  // Lab3.2 -> 重载
  update_current();
  return &(*cached_value);
}

BlockIterator& BlockIterator::operator++() {
  // TODO: Lab3.2 ++ 重载
  // ? 在后续的Lab实现事务后，你可能需要对这个函数进行返修
  if (block && current_index < block->size()) {
    auto prev_idx = current_index;
    auto prev_offset = block->get_offset_at(prev_idx);
    auto prev_entry = block->get_entry_at(prev_offset);

    ++current_index;

    // 跳过相同的key
    while (block && current_index < block->size()) {
      auto cur_offset = block->get_offset_at(current_index);
      auto cur_entry = block->get_entry_at(cur_offset);
      if (cur_entry.key != prev_entry.key) {
        break;
      }
      // 可能会连续出现多个key, 但由不同事务创建, 同样的key直接跳过
      ++current_index;
    }

    // 出现不同的key时, 还需要跳过不可见事务的键值对
    skip_by_tranc_id();
  }
  return *this;
}

bool BlockIterator::operator==(const BlockIterator& other) const {
  // TODO: Lab3.2 == 重载
  if (block == nullptr && other.block == nullptr) {
    return true;
  }
  if (block == nullptr || other.block == nullptr) {
    return false;
  }
  return current_index == other.current_index && block == other.block;
}

bool BlockIterator::operator!=(const BlockIterator& other) const {
  // TODO: Lab3.2 != 重载
  return !(*this == other);
}

BlockIterator::value_type BlockIterator::operator*() const {
  // TODO: Lab3.2 * 重载
  update_current();
  if (cached_value.has_value()) {
    return *cached_value;
  } else {
    throw std::runtime_error("Dereferencing end iterator or invalid iterator");
  }
}

bool BlockIterator::is_end() {
  return current_index == block->offsets.size();
}

void BlockIterator::update_current() const {
  // TODO: Lab3.2 更新当前指针
  // ? 该函数是可选的实现, 你可以采用自己的其他方案实现->, 而不是使用
  // ? cached_value 来缓存当前指针
  if (block && current_index < block->size()) {
    size_t offset = block->get_offset_at(current_index);
    cached_value = std::make_pair(block->get_key_at(offset), block->get_value_at(offset));
  } else {
    cached_value = std::nullopt;
  }
}

void BlockIterator::skip_by_tranc_id() {
  // TODO: Lab3.2 * 跳过事务ID
  // ? 只是进行标记以供你在后续Lab实现事务功能后修改
  // ? 现在你不需要考虑这个函数
  if (block && tranc_id_ != 0) {
    while (current_index < block->size()) {
      size_t offset = block->get_offset_at(current_index);
      uint64_t entry_tranc_id = block->get_tranc_id_at(offset);
      if (entry_tranc_id <= tranc_id_) {
        break;  // 找到一个可见的记录
      }
      ++current_index;
    }
  }
}
}  // namespace tiny_lsm