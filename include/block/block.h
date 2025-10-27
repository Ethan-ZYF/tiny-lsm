/**
 * @file block.h
 * @brief Block data structure for LSM-Tree storage engine
 * @details Implements a block-based storage format with memory layout as described in
 *          https://skyzh.github.io/mini-lsm/week1-03-block.html
 *
 * Memory Layout:
 * -----------------------------------------------------------------------------
 * |             Data Section           |      Offset Section |     Extra      |
 * -----------------------------------------------------------------------------
 * |Entry#1|Entry#2|...|Entry#N|Offset#1|Offset#2|...|Offset#N|num_of_elements |
 * -----------------------------------------------------------------------------
 *
 * Entry Format:
 * ---------------------------------------------------------------------
 * |                           Entry #1 |                          ... |
 * --------------------------------------------------------------|-----|
 * |key_len (2B)|key(keylen)|val_len(2B)|val(vallen)|tranc_id(8B)| ... |
 * ---------------------------------------------------------------------
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace tiny_lsm {
class BlockIterator;

/**
 * @class Block
 * @brief A block-based storage unit for key-value pairs with transaction support
 * @details Implements a block structure that stores key-value entries with transaction IDs.
 *          Supports encoding/decoding, binary search, and transaction visibility.
 */
class Block : public std::enable_shared_from_this<Block> {
  friend BlockIterator;

 private:
  std::vector<uint8_t> data;      ///< Raw block data storage
  std::vector<uint16_t> offsets;  ///< Entry offset index for fast access
  size_t capacity;                ///< Maximum capacity of the block

  /**
   * @struct Entry
   * @brief Represents a key-value entry with transaction ID
   */
  struct Entry {
    std::string key;      ///< Key string
    std::string value;    ///< Value string
    uint64_t tranc_id;    ///< Transaction ID for visibility control
  };

  /**
   * @brief Get entry at specified offset
   * @param offset Byte offset within the block
   * @return Entry structure containing key, value, and transaction ID
   */
  Entry get_entry_at(size_t offset) const;

  /**
   * @brief Get key at specified offset
   * @param offset Byte offset within the block
   * @return Key string
   */
  std::string get_key_at(size_t offset) const;

  /**
   * @brief Get value at specified offset
   * @param offset Byte offset within the block
   * @return Value string
   */
  std::string get_value_at(size_t offset) const;

  /**
   * @brief Get transaction ID at specified offset
   * @param offset Byte offset within the block
   * @return Transaction ID
   */
  uint64_t get_tranc_id_at(size_t offset) const;

  /**
   * @brief Compare key at offset with target key
   * @param offset Byte offset within the block
   * @param target Target key to compare against
   * @return Comparison result (negative if less, 0 if equal, positive if greater)
   */
  int compare_key_at(size_t offset, const std::string& target) const;

  /**
   * @brief Adjust index based on transaction ID visibility
   * @param idx Current index
   * @param tranc_id Transaction ID for visibility check
   * @return Adjusted index position
   */
  int adjust_idx_by_tranc_id(size_t idx, uint64_t tranc_id);

  /**
   * @brief Check if key at index matches target key
   * @param idx Index position
   * @param target_key Target key to match
   * @return true if keys match, false otherwise
   */
  bool is_same_key(size_t idx, const std::string& target_key) const;

 public:
  /**
   * @brief Default constructor
   */
  Block() = default;

  /**
   * @brief Constructor with specified capacity
   * @param capacity Maximum size of the block
   */
  Block(size_t capacity);

  /**
   * @brief Encode block to binary format
   * @param with_hash Whether to include hash in encoding (default: true)
   * @return Encoded binary data
   * @note This encoding function does not include hash by default
   */
  std::vector<uint8_t> encode(bool with_hash = true);

  /**
   * @brief Decode block from binary format
   * @param encoded Binary encoded data
   * @param with_hash Whether the encoded data includes hash (default: true)
   * @return Shared pointer to decoded Block object
   * @note This decoding function can specify whether the slice includes hash
   */
  static std::shared_ptr<Block> decode(const std::vector<uint8_t>& encoded, bool with_hash = true);

  /**
   * @brief Get the first key in the block
   * @return First key string
   */
  std::string get_first_key();

  /**
   * @brief Get offset at specified index
   * @param idx Index position
   * @return Byte offset
   */
  size_t get_offset_at(size_t idx) const;

  /**
   * @brief Add entry to the block
   * @param key Key to add
   * @param value Value to add
   * @param tranc_id Transaction ID
   * @param force_write Whether to force write even if block is full
   * @return true if entry was added successfully, false otherwise
   */
  bool add_entry(const std::string& key, const std::string& value, uint64_t tranc_id, bool force_write);

  /**
   * @brief Get value using binary search
   * @param key Key to search for
   * @param tranc_id Transaction ID for visibility
   * @return Optional value if found
   */
  std::optional<std::string> get_value_binary(const std::string& key, uint64_t tranc_id);

  /**
   * @brief Get total size of the block
   * @return Size in bytes
   */
  size_t size() const;

  /**
   * @brief Get current size of the block
   * @return Current size in bytes
   */
  size_t cur_size() const;

  /**
   * @brief Check if block is empty
   * @return true if empty, false otherwise
   */
  bool is_empty() const;

  /**
   * @brief Get index using binary search
   * @param key Key to search for
   * @param tranc_id Transaction ID for visibility
   * @return Optional index position if found
   */
  std::optional<size_t> get_idx_binary(const std::string& key, uint64_t tranc_id);

  /**
   * @brief Get iterators based on predicate function [left closed, right open)
   * @param tranc_id Transaction ID for visibility
   * @param func Predicate function for filtering
   * @return Optional pair of iterators (begin, end)
   */
  std::optional<std::pair<std::shared_ptr<BlockIterator>, std::shared_ptr<BlockIterator>>> get_monotony_predicate_iters(
      uint64_t tranc_id, std::function<int(const std::string&)> func);

  /**
   * @brief Get begin iterator
   * @param tranc_id Transaction ID for visibility (default: 0)
   * @return Block iterator
   */
  BlockIterator begin(uint64_t tranc_id = 0);

  /**
   * @brief Get iterators for prefix matching
   * @param tranc_id Transaction ID for visibility
   * @param preffix Prefix string to match
   * @return Optional pair of iterators (begin, end)
   */
  std::optional<std::pair<std::shared_ptr<BlockIterator>, std::shared_ptr<BlockIterator>>> iters_preffix(
      uint64_t tranc_id, const std::string& preffix);

  /**
   * @brief Get end iterator
   * @return Block iterator pointing to end
   */
  BlockIterator end();
};
}  // namespace tiny_lsm