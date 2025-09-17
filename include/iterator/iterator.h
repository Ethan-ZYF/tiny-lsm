#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <queue>
#include <string>
#include <utility>

/**
 * @file iterator.h
 * @brief Defines the core iterator interfaces and concrete iterator types for TinyLSM.
 *
 * This file specifies the abstract `BaseIterator` class, which provides a polymorphic
 * interface for all iterators in the system. It also defines `HeapIterator`, a key
 * component used for merging multiple sorted streams of key-value pairs during
 * compaction and reads.
 */

namespace tiny_lsm {

/**
 * @enum IteratorType
 * @brief Enumerates the different types of iterators used within the LSM tree.
 *
 * This enum is used for identifying the concrete type of a `BaseIterator` pointer,
 * which can be useful for debugging or type-specific optimizations.
 */
enum class IteratorType {
  SkipListIterator,  ///< An iterator over a `SkipList`.
  MemTableIterator,  ///< An iterator over a `MemTable`.
  SstIterator,       ///< An iterator over a single `SSTable`.
  HeapIterator,      ///< A heap-based iterator for merging multiple other iterators.
  TwoMergeIterator,  ///< A specialized iterator for merging two other iterators.
  ConcactIterator,   ///< An iterator that concatenates multiple iterators sequentially.
  LevelIterator,     ///< An iterator over a whole level of the LSM tree.
  Undefined,         ///< An undefined or uninitialized iterator type.
};

/**
 * @class BaseIterator
 * @brief An abstract base class defining the common interface for all iterators in TinyLSM.
 *
 * This class establishes a polymorphic interface for iterating over key-value pairs.
 * It includes standard iterator operations like incrementing and dereferencing, as well
 * as methods specific to the LSM-tree context, such as transaction visibility checks
 * (`get_tranc_id`) and validity checks (`is_valid`). All concrete iterators in the
 * system must inherit from this class.
 */
class BaseIterator {
 public:
  using value_type = std::pair<std::string, std::string>;
  using pointer = value_type*;
  using reference = value_type&;

  /**
   * @brief Virtual destructor.
   */
  virtual ~BaseIterator() = default;

  /**
   * @brief Move to the next element (prefix increment).
   * @return Reference to this iterator.
   */
  virtual BaseIterator& operator++() = 0;
  /**
   * @brief Check if two iterators are equal.
   * @param other The other iterator.
   * @return True if equal, false otherwise.
   */
  virtual bool operator==(const BaseIterator& other) const = 0;
  /**
   * @brief Check if two iterators are not equal.
   * @param other The other iterator.
   * @return True if not equal, false otherwise.
   */
  virtual bool operator!=(const BaseIterator& other) const = 0;
  /**
   * @brief Dereference the iterator to get the current key-value pair.
   * @return The current key-value pair.
   */
  virtual value_type operator*() const = 0;
  /**
   * @brief Get the type of this iterator.
   * @return IteratorType enum value.
   */
  virtual IteratorType get_type() const = 0;
  /**
   * @brief Get the transaction id for visibility.
   * @return Transaction id.
   */
  virtual uint64_t get_tranc_id() const = 0;
  /**
   * @brief Check if the iterator is at the end.
   * @return True if at end, false otherwise.
   */
  virtual bool is_end() const = 0;
  /**
   * @brief Check if the iterator is valid (not at end and points to a valid element).
   * @return True if valid, false otherwise.
   */
  virtual bool is_valid() const = 0;
};

class SstIterator;
// *************************** SearchItem ***************************
/**
 * @struct SearchItem
 * @brief A structure used by merge iterators to hold an item from a source iterator.
 *
 * This struct encapsulates a key-value pair along with metadata, such as its
 * source index and level. It's primarily used as the element type in the
 * `HeapIterator`'s priority queue to facilitate merging.
 */
struct SearchItem {
  std::string key_;    ///< The key of the item.
  std::string value_;  ///< The value of the item.
  uint64_t tranc_id_;  ///< The transaction ID for visibility checks.
  int idx_;            ///< The index of the source iterator this item came from.
  int level_;          ///< The LSM level this item came from (relevant for SST iterators).

  SearchItem() = default;
  /**
   * @brief Construct a SearchItem.
   * @param k Key
   * @param v Value
   * @param i Index of the source.
   * @param l Level of the source.
   * @param tranc_id Transaction id.
   */
  SearchItem(std::string k, std::string v, int i, int l, uint64_t tranc_id)
      : key_(std::move(k)), value_(std::move(v)), idx_(i), level_(l), tranc_id_(tranc_id) {}
};

/**
 * @brief Less-than comparison for SearchItem (for min-heap ordering).
 * Compares primarily by key, then by transaction ID in descending order to prioritize newer versions.
 */
bool operator<(const SearchItem& a, const SearchItem& b);

/**
 * @brief Greater-than comparison for SearchItem (for min-heap ordering).
 * This is the default comparator for `std::priority_queue`.
 */
bool operator>(const SearchItem& a, const SearchItem& b);

/**
 * @brief Equality comparison for SearchItem.
 */
bool operator==(const SearchItem& a, const SearchItem& b);

// *************************** HeapIterator ***************************
/**
 * @class HeapIterator
 * @brief A merge iterator that combines multiple sorted iterators into a single sorted stream.
 *
 * This iterator uses a min-heap (`std::priority_queue`) to efficiently merge multiple
 * sorted sequences of key-value pairs. It is a fundamental building block for compaction
 * and for creating a unified view across multiple MemTables and SSTable levels.
 * The iterator is also transaction-aware, ensuring that it only yields key-value pairs
 * visible to its specified transaction ID.
 */
class HeapIterator : public BaseIterator {
  friend class SstIterator;

 public:
  /**
   * @brief Default constructor. Creates an invalid iterator.
   */
  HeapIterator() = default;
  /**
   * @brief Construct a HeapIterator from a vector of initial items and a max transaction id.
   * @param item_vec A vector of `SearchItem`s, typically the first item from each source iterator.
   * @param max_tranc_id The maximum transaction id for visibility checks.
   */
  HeapIterator(std::vector<SearchItem> item_vec, uint64_t max_tranc_id);
  /**
   * @brief Pointer access to the current key-value pair.
   * @return Pointer to the current value_type.
   */
  pointer operator->() const;
  /**
   * @brief Dereference to get the current key-value pair.
   * @return The current key-value pair.
   */
  virtual value_type operator*() const override;
  /**
   * @brief Move to the next element (prefix increment).
   * @return Reference to this iterator.
   */
  BaseIterator& operator++() override;
  /**
   * @brief Deleted postfix increment operator to prevent accidental copies.
   */
  BaseIterator operator++(int) = delete;
  /**
   * @brief Check if two HeapIterators are equal.
   * @param other The other iterator.
   * @return True if both are at the same state (or both are at the end), false otherwise.
   */
  virtual bool operator==(const BaseIterator& other) const override;
  /**
   * @brief Check if two HeapIterators are not equal.
   * @param other The other iterator.
   * @return True if they are in different states, false otherwise.
   */
  virtual bool operator!=(const BaseIterator& other) const override;

  /**
   * @brief Get the type of this iterator.
   * @return Always returns `IteratorType::HeapIterator`.
   */
  virtual IteratorType get_type() const override;
  /**
   * @brief Get the transaction id for visibility.
   * @return The maximum transaction id this iterator can see.
   */
  virtual uint64_t get_tranc_id() const override;
  /**
   * @brief Check if the iterator has exhausted all items.
   * @return True if the heap is empty, false otherwise.
   */
  virtual bool is_end() const override;
  /**
   * @brief Check if the iterator is valid (i.e., not at the end).
   * @return True if the heap is not empty, false otherwise.
   */
  virtual bool is_valid() const override;

 private:
  /**
   * @brief Check if the item at the top of the heap is visible to the current transaction.
   * @return True if the item is visible, false otherwise.
   */
  bool top_value_legal() const;

  /**
   * @brief Advances the iterator past any items that are not visible to the current transaction ID.
   */
  void skip_by_tranc_id();

  /**
   * @brief Lazily updates the `current` pointer to point to the key-value pair at the top of the heap.
   */
  void update_current() const;

 private:
  std::priority_queue<SearchItem, std::vector<SearchItem>, std::greater<SearchItem>>
      items;                                    ///< Min-heap of `SearchItem`s.
  mutable std::shared_ptr<value_type> current;  ///< Lazily-populated pointer to the current element.
  uint64_t max_tranc_id_ = 0;                   ///< Maximum transaction id for visibility.
};
}  // namespace tiny_lsm