/**
 * @file block.h
 * @brief Defines the Block class, a fundamental on-disk data structure for SSTables.
 *
 * This file contains the declaration for the Block class, which is responsible for
 * storing sorted key-value pairs in a serialized format. It includes functionality
 * for building, encoding, and decoding blocks, as well as for iterating over their contents.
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

/**
 * @section block_layout Block Memory Layout
 * @brief The internal memory layout of a serialized Block.
 * @see https://skyzh.github.io/mini-lsm/week1-03-block.html
 *
 * @verbatim
  ----------------------------------------------------------------------------------------------------
  |             Data Section             |              Offset Section             |      Extra      |
  ----------------------------------------------------------------------------------------------------
  | Entry #1 | Entry #2 | ... | Entry #N | Offset #1 | Offset #2 | ... | Offset #N | num_of_elements |
  ----------------------------------------------------------------------------------------------------

  Each Entry is structured as follows:
  ------------------------------------------------------------------------------------------------
  | key_len (2B) | key (variable) | val_len (2B) | value (variable) | transaction_id (8B) | ... |
  ------------------------------------------------------------------------------------------------
 @endverbatim
 *
 * - **Data Section**: Contains all entries stored sequentially.
 * - **Offset Section**: An array of `uint16_t` values, where each value is the starting offset of an entry in the Data Section.
 * - **Extra**: A final `uint16_t` that stores the total number of entries (`num_of_elements`).
 */

namespace tiny_lsm {
class BlockIterator;

/**
 * @class Block
 * @brief Represents a block of sorted key-value pairs.
 *
 * A Block is the smallest unit of data read from or written to an SSTable. It contains
 * a collection of key-value pairs sorted by key. This class provides methods to
 * build a block in memory (`add_entry`), serialize it into a byte vector (`encode`),
 * deserialize it from a byte vector (`decode`), and search for values (`get_value_binary`).
 * It uses `std::enable_shared_from_this` to safely create `std::shared_ptr`s for iterators.
 */
class Block : public std::enable_shared_from_this<Block> {
  friend BlockIterator;

 private:
  std::vector<uint8_t> data;      ///< Raw byte buffer containing all serialized entries.
  std::vector<uint16_t> offsets;  ///< Offsets pointing to the start of each entry within the `data` buffer.
  size_t capacity;                ///< The target maximum size of the block in bytes.

  /**
   * @struct Entry
   * @brief A temporary, deserialized representation of a key-value entry.
   */
  struct Entry {
    std::string key;      ///< The key of the entry.
    std::string value;    ///< The value of the entry.
    uint64_t tranc_id;    ///< The transaction ID associated with the entry for visibility checks.
  };

  /**
   * @brief Deserializes a full entry from a given offset in the data buffer.
   * @param offset The starting position of the entry in the `data` buffer.
   * @return The deserialized Entry struct.
   */
  Entry get_entry_at(size_t offset) const;

  /**
   * @brief Deserializes just the key from a given offset.
   * @param offset The starting position of the entry in the `data` buffer.
   * @return The deserialized key string.
   */
  std::string get_key_at(size_t offset) const;

  /**
   * @brief Deserializes just the value from a given offset.
   * @param offset The starting position of the entry in the `data` buffer.
   * @return The deserialized value string.
   */
  std::string get_value_at(size_t offset) const;

  /**
   * @brief Deserializes just the transaction ID from a given offset.
   * @param offset The starting position of the entry in the `data` buffer.
   * @return The transaction ID.
   */
  uint64_t get_tranc_id_at(size_t offset) const;

  /**
   * @brief Compares a target key with the key at a given offset without full deserialization.
   * @param offset The starting position of the entry in the `data` buffer.
   * @param target The key to compare against.
   * @return An integer < 0 if the key at offset is smaller, > 0 if larger, and 0 if equal.
   */
  int compare_key_at(size_t offset, const std::string& target) const;

  /**
   * @brief Adjusts an index to the first entry visible to the given transaction ID.
   * @param idx The starting index in the `offsets` vector.
   * @param tranc_id The transaction ID for the visibility check.
   * @return The adjusted index.
   */
  int adjust_idx_by_tranc_id(size_t idx, uint64_t tranc_id);

  /**
   * @brief Checks if the key at a given index is the same as the target key.
   * @param idx The index in the `offsets` vector.
   * @param target_key The key to compare against.
   * @return True if the keys are identical, false otherwise.
   */
  bool is_same_key(size_t idx, const std::string& target_key) const;

  /**
   * @brief Computes the hash of a byte slice.
   * @param data Pointer to the data.
   * @param len Length of the data.
   * @return The computed 32-bit hash.
   */
  static uint32_t compute_hash(const uint8_t* data, size_t len);

 public:
  /**
   * @brief Default constructor.
   */
  Block() = default;

  /**
   * @brief Constructs a block with a specified capacity.
   * @param capacity The target maximum size for the block in bytes.
   */
  Block(size_t capacity);

  /**
   * @brief Encodes the block's in-memory data into a serialized byte vector.
   * @note This encoding function does NOT include a checksum/hash.
   * @return A byte vector containing the serialized block data.
   */
  std::vector<uint8_t> encode();

  /**
   * @brief Decodes a byte vector into a Block object.
   * @note This decoding function can optionally handle a slice that includes a hash.
   * @param encoded The byte vector to decode.
   * @param with_hash If true, assumes the last 4 bytes are a checksum and validates them.
   * @return A shared pointer to the newly created Block object.
   */
  static std::shared_ptr<Block> decode(const std::vector<uint8_t>& encoded, bool with_hash = false);

  /**
   * @brief Gets the first key in the block.
   * @return The first key as a string. Returns an empty string if the block is empty.
   */
  std::string get_first_key();

  /**
   * @brief Gets the offset of the entry at a specific index.
   * @param idx The index of the entry.
   * @return The starting offset in bytes.
   */
  size_t get_offset_at(size_t idx) const;

  /**
   * @brief Adds a new key-value entry to the block.
   * @param key The key to add.
   * @param value The value to add.
   * @param tranc_id The transaction ID for the entry.
   * @param force_write If true, adds the entry even if it exceeds capacity (for the first entry).
   * @return True if the entry was added successfully, false if the block is full.
   */
  bool add_entry(const std::string& key, const std::string& value, uint64_t tranc_id, bool force_write);

  /**
   * @brief Performs a binary search to find the value associated with a key.
   * @param key The key to look for.
   * @param tranc_id The transaction ID for visibility checks.
   * @return An `std::optional<std::string>` containing the value if found and visible, otherwise `std::nullopt`.
   */
  std::optional<std::string> get_value_binary(const std::string& key, uint64_t tranc_id);

  /**
   * @brief Returns the number of entries in the block.
   * @return The number of entries.
   */
  size_t size() const;

  /**
   * @brief Returns the current serialized size of the block in bytes.
   * @return The current size.
   */
  size_t cur_size() const;

  /**
   * @brief Checks if the block is empty.
   * @return True if the block contains no entries, false otherwise.
   */
  bool is_empty() const;

  /**
   * @brief Performs a binary search to find the index of an entry by key.
   * @param key The key to look for.
   * @param tranc_id The transaction ID for visibility checks.
   * @return An `std::optional<size_t>` containing the index if found, otherwise `std::nullopt`.
   */
  std::optional<size_t> get_idx_binary(const std::string& key, uint64_t tranc_id);

  /**
   * @brief Returns a pair of iterators for a range defined by a monotonic predicate.
   * The range is [start, end).
   * @param tranc_id The transaction ID for the iterators.
   * @param func A function that defines the range.
   * @return An optional pair of BlockIterators.
   */
  std::optional<std::pair<std::shared_ptr<BlockIterator>, std::shared_ptr<BlockIterator>>> get_monotony_predicate_iters(
      uint64_t tranc_id, std::function<int(const std::string&)> func);

  /**
   * @brief Returns an iterator to the beginning of the block.
   * @param tranc_id The transaction ID for the iterator.
   * @return A BlockIterator positioned at the first valid entry.
   */
  BlockIterator begin(uint64_t tranc_id = 0);

  /**
   * @brief Returns a pair of iterators for a range of keys matching a given prefix.
   * @param tranc_id The transaction ID for the iterators.
   * @param preffix The key prefix to match.
   * @return An optional pair of BlockIterators defining the [start, end) range.
   */
  std::optional<std::pair<std::shared_ptr<BlockIterator>, std::shared_ptr<BlockIterator>>> iters_preffix(
      uint64_t tranc_id, const std::string& preffix);

  /**
   * @brief Returns a past-the-end iterator for the block.
   * @return A BlockIterator representing the end of the sequence.
   */
  BlockIterator end();
};
}  // namespace tiny_lsm