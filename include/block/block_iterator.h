/**
 * @file block_iterator.h
 * @brief Defines the iterator for traversing key-value pairs within a Block.
 *
 * This file contains the declaration of the BlockIterator class, which provides
 * a forward iterator interface for reading entries stored in a data block (Block).
 * The iterator is transaction-aware, meaning it will only expose data visible
 * to its transaction ID.
 */
#pragma once

#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include "../iterator/iterator.h"

namespace tiny_lsm {
class Block;

/**
 * @class BlockIterator
 * @brief An iterator for traversing key-value pairs within a single data block (Block).
 *
 * This class implements a standard C++ forward iterator (`std::forward_iterator_tag`)
 * for iterating over key-value pairs within a `Block`. It handles the parsing of the
 * internal block structure. A key feature is its transaction support; it automatically
 * skips entries that are not visible to the transaction ID (`tranc_id_`) it was created with.
 *
 * The iterator uses lazy evaluation: the key-value pair is fully parsed and cached
 * only when accessed via `operator*` or `operator->`.
 */
class BlockIterator {
 public:
  // Standard iterator typedefs to be compliant with std::iterator_traits.
  using iterator_category = std::forward_iterator_tag;  ///< The iterator category.
  using value_type =
      std::pair<std::string, std::string>;  ///< The type of the value returned by dereferencing the iterator.
  using difference_type =
      std::ptrdiff_t;  ///< A signed integer type that can be used to identify the distance between iterators.
  using pointer = const value_type*;    ///< The type of a pointer to the value.
  using reference = const value_type&;  ///< The type of a reference to the value.

  /**
   * @brief Constructs a BlockIterator starting from a specific entry index.
   * @param b A shared pointer to the Block to be iterated over.
   * @param index The starting index of the entry within the block.
   * @param tranc_id The current transaction ID for visibility checks.
   */
  BlockIterator(std::shared_ptr<Block> b, size_t index, uint64_t tranc_id);

  /**
   * @brief Constructs a BlockIterator by seeking to a specified key.
   *
   * This constructor performs a search within the block to find the first entry
   * whose key is greater than or equal to the provided key. The iterator is then
   * positioned at that entry.
   *
   * @param b A shared pointer to the Block to be iterated over.
   * @param key The key to seek for.
   * @param tranc_id The current transaction ID for visibility checks.
   */
  BlockIterator(std::shared_ptr<Block> b, const std::string& key, uint64_t tranc_id);

  /**
   * @brief Default constructor. Creates a "past-the-end" iterator.
   *
   * An iterator constructed this way is considered to be at the end of any sequence.
   */
  BlockIterator() : block(nullptr), current_index(0), tranc_id_(0) {}  // end iterator

  // Iterator operations
  /**
   * @brief Accesses the current key-value pair.
   * @return A const pointer to the current value_type pair.
   */
  pointer operator->() const;

  /**
   * @brief Advances the iterator to the next valid entry (prefix increment).
   * @return A reference to the incremented iterator.
   */
  BlockIterator& operator++();

  /**
   * @brief Postfix increment is deleted to prevent accidental copies.
   */
  BlockIterator operator++(int) = delete;

  /**
   * @brief Compares this iterator for equality with another.
   * @param other The other iterator to compare against.
   * @return true if both iterators point to the same entry or are both past-the-end.
   */
  bool operator==(const BlockIterator& other) const;

  /**
   * @brief Compares this iterator for inequality with another.
   * @param other The other iterator to compare against.
   * @return true if the iterators point to different entries.
   */
  bool operator!=(const BlockIterator& other) const;

  /**
   * @brief Dereferences the iterator to get the current key-value pair.
   * @return The current value_type pair.
   */
  value_type operator*() const;

  /**
   * @brief Checks if the iterator has reached the end of the block.
   * @return true if the iterator is at the end, false otherwise.
   */
  bool is_end();

 private:
  /**
   * @brief Lazily loads and caches the current key-value pair.
   *
   * This function is called internally when the iterator is dereferenced. It reads
   * the data at `current_index` from the `Block`, parses it into a key-value pair,
   * and stores it in `cached_value`. This avoids reparsing on subsequent accesses.
   * It is marked `mutable` so it can be called from const methods.
   */
  void update_current() const;

  /**
   * @brief Skips the iterator over any entries not visible to the current transaction.
   *
   * This method is called after construction and after each increment. It checks
   * the transaction ID of the current entry and increments `current_index` until
   * an entry visible to `tranc_id_` is found, or the end of the block is reached.
   */
  void skip_by_tranc_id();

 private:
  std::shared_ptr<Block> block;  ///< A shared pointer to the Block being iterated.
  size_t current_index;          ///< The index of the current entry in the block's offset array.
  uint64_t tranc_id_;            ///< The ID of the current transaction, used for visibility checks.

  /**
   * @brief Caches the current key-value pair to avoid reparsing.
   *
   * The `mutable` keyword allows this member to be modified within const methods
   * (like `operator*` and `operator->`), which is essential for the lazy-loading mechanism.
   */
  mutable std::optional<value_type> cached_value;
};
}  // namespace tiny_lsm