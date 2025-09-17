#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <queue>
#include <string>
#include <utility>

/**
 * @file iterator.h
 * @brief Iterator interfaces and types for TinyLSM.
 */

namespace tiny_lsm {

enum class IteratorType {
  SkipListIterator,  ///< Iterator for SkipList
  MemTableIterator,  ///< Iterator for MemTable
  SstIterator,       ///< Iterator for SSTable
  HeapIterator,      ///< Heap-based merge iterator
  TwoMergeIterator,  ///< Two-way merge iterator
  ConcactIterator,   ///< Concatenation iterator
  LevelIterator,     ///< Level iterator
  Undefined,         ///< Undefined iterator type
};

class BaseIterator {
 public:
  using value_type = std::pair<std::string, std::string>;
  using pointer = value_type*;
  using reference = value_type&;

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
struct SearchItem {
  std::string key_;    ///< Key
  std::string value_;  ///< Value
  uint64_t tranc_id_;  ///< Transaction id
  int idx_;            ///< Index in the source
  int level_;          ///< Level from which this item comes (for SST)

  SearchItem() = default;
  /**
   * @brief Construct a SearchItem.
   * @param k Key
   * @param v Value
   * @param i Index
   * @param l Level
   * @param tranc_id Transaction id
   */
  SearchItem(std::string k, std::string v, int i, int l, uint64_t tranc_id)
      : key_(std::move(k)), value_(std::move(v)), idx_(i), level_(l), tranc_id_(tranc_id) {}
};

bool operator<(const SearchItem& a, const SearchItem& b);
/**
 * @brief Less-than comparison for SearchItem (for heap ordering).
 */
bool operator>(const SearchItem& a, const SearchItem& b);
/**
 * @brief Greater-than comparison for SearchItem (for heap ordering).
 */
bool operator==(const SearchItem& a, const SearchItem& b);
/**
 * @brief Equality comparison for SearchItem.
 */

// *************************** HeapIterator ***************************
class HeapIterator : public BaseIterator {
  friend class SstIterator;

 public:
  /**
   * @brief Default constructor.
   */
  HeapIterator() = default;
  /**
   * @brief Construct from a vector of SearchItems and a max transaction id.
   * @param item_vec Vector of SearchItems
   * @param max_tranc_id Maximum transaction id for visibility
   */
  HeapIterator(std::vector<SearchItem> item_vec, uint64_t max_tranc_id);
  /**
   * @brief Pointer access to the current value.
   * @return Pointer to the current value_type
   */
  pointer operator->() const;
  /**
   * @brief Dereference to get the current key-value pair.
   * @return The current key-value pair
   */
  virtual value_type operator*() const override;
  /**
   * @brief Move to the next element (prefix increment).
   * @return Reference to this iterator
   */
  BaseIterator& operator++() override;
  /**
   * @brief Deleted postfix increment operator.
   */
  BaseIterator operator++(int) = delete;
  /**
   * @brief Check if two iterators are equal.
   * @param other The other iterator
   * @return True if equal, false otherwise
   */
  virtual bool operator==(const BaseIterator& other) const override;
  /**
   * @brief Check if two iterators are not equal.
   * @param other The other iterator
   * @return True if not equal, false otherwise
   */
  virtual bool operator!=(const BaseIterator& other) const override;

  /**
   * @brief Get the type of this iterator.
   * @return IteratorType enum value
   */
  virtual IteratorType get_type() const override;
  /**
   * @brief Get the transaction id for visibility.
   * @return Transaction id
   */
  virtual uint64_t get_tranc_id() const override;
  /**
   * @brief Check if the iterator is at the end.
   * @return True if at end, false otherwise
   */
  virtual bool is_end() const override;
  /**
   * @brief Check if the iterator is valid (not at end and points to a valid element).
   * @return True if valid, false otherwise
   */
  virtual bool is_valid() const override;

 private:
  /**
   * @brief Check if the top value in the heap is legal (visible).
   * @return True if legal, false otherwise
   */
  bool top_value_legal() const;

  /**
   * @brief Skip items with invisible transaction ids (if transaction is enabled).
   */
  void skip_by_tranc_id();

  /**
   * @brief Update the current value pointer.
   */
  void update_current() const;

 private:
  std::priority_queue<SearchItem, std::vector<SearchItem>, std::greater<SearchItem>> items;  ///< Heap of SearchItems
  mutable std::shared_ptr<value_type> current;  ///< Pointer to the current element
  uint64_t max_tranc_id_ = 0;                   ///< Maximum transaction id for visibility
};
}  // namespace tiny_lsm