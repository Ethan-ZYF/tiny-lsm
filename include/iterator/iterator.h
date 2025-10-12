/**
 * @file iterator.h
 * @brief Core iterator interfaces and implementations for TinyLSM
 * @author TinyLSM Development Team
 * @date Current development
 * @version 1.0
 *
 * This file defines the iterator hierarchy for the LSM tree including:
 * - BaseIterator: Abstract base for all iterators
 * - HeapIterator: Merge iterator for multiple streams
 * - SearchItem: Helper structure for merge operations
 * - IteratorType: Enumeration of iterator types
 *
 * @see @ref lsm_iterators_page for comprehensive documentation
 * @ingroup lsm_iterators
 */

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <queue>
#include <string>
#include <utility>

/**
 * @brief Forward declaration for SstIterator
 * This allows the iterator.h file to reference SstIterator without
 * including the full SST header, reducing compilation dependencies.
 */
class SstIterator;

namespace tiny_lsm {

/**
 * @defgroup iterator_types Iterator Types
 * @brief Enumeration of available iterator types in the LSM tree
 * @ingroup lsm_iterators
 */

/**
 * @enum IteratorType
 * @brief Enumerates the different types of iterators used within the LSM tree.
 *
 * This enum is used for identifying the concrete type of a `BaseIterator` pointer,
 * which can be useful for debugging, type-specific optimizations, and runtime
 * type checking in polymorphic scenarios.
 *
 * @section iterator_type_usage Usage
 * The iterator type can be queried at runtime to determine the concrete type
 * of a BaseIterator pointer for specialized handling or debugging purposes.
 *
 * @code
 * BaseIterator* iter = get_iterator();
 * switch (iter->get_type()) {
 *     case IteratorType::SstIterator:
 *         // Handle SST iterator specifically
 *         break;
 *     case IteratorType::HeapIterator:
 *         // Handle heap merge iterator
 *         break;
 *     // ... other cases
 * }
 * @endcode
 *
 * @ingroup iterator_types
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
 * This class establishes a polymorphic interface for iterating over key-value pairs
 * across different storage layers of the LSM tree. It provides standard iterator
 * operations like incrementing and dereferencing, as well as methods specific to
 * the LSM-tree context, such as transaction visibility checks and validity checks.
 *
 * @section base_iterator_design Design Principles
 * - **Polymorphic Interface**: All iterators inherit from this base class
 * - **Transaction Awareness**: Built-in support for MVCC visibility
 * - **Standard Iterator Interface**: Compatible with STL iterator patterns
 * - **Exception Safety**: Strong exception guarantees for all operations
 * - **Memory Efficient**: Minimal overhead for polymorphic dispatch
 *
 * @section base_iterator_usage Usage Patterns
 * @subsection basic_iteration Basic Iteration
 * @code
 * BaseIterator* iter = get_iterator();
 * auto end = get_end_iterator();
 *
 * for (; *iter != *end; ++(*iter)) {
 *     auto [key, value] = **iter;
 *     // Process key-value pair
 * }
 * @endcode
 *
 * @subsection polymorphic_usage Polymorphic Usage
 * @code
 * std::vector<std::unique_ptr<BaseIterator>> iterators;
 * iterators.push_back(std::make_unique<SstIterator>(sst, tranc_id));
 * iterators.push_back(std::make_unique<MemTableIterator>(memtable, tranc_id));
 *
 * for (auto& iter : iterators) {
 *     while (iter->is_valid()) {
 *         auto [key, value] = iter->operator*();
 *         // Process regardless of concrete type
 *         ++(*iter);
 *     }
 * }
 * @endcode
 *
 * @section base_iterator_transaction_support Transaction Support
 * All iterators support transaction visibility through:
 * - **get_tranc_id()**: Returns the maximum transaction ID visible to this iterator
 * - **Built-in Filtering**: Automatically filters out invisible versions
 * - **Consistent Views**: Provides snapshot isolation for REPEATABLE_READ and above
 *
 * @section base_iterator_performance Performance Characteristics
 * - **Virtual Dispatch Overhead**: ~1-2 CPU cycles per operation
 * - **Memory Overhead**: 8 bytes for vtable pointer
 * - **Exception Safety**: No overhead in normal execution path
 * - **Cache Friendliness**: Good locality for frequently used operations
 *
 * @see HeapIterator for merge iterator implementation
 * @see SstIterator for SST traversal
 * @see LevelIterator for level-wise iteration
 * @see @ref lsm_iterators_page for comprehensive iterator documentation
 * @ingroup lsm_iterators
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
 *
 * @section heap_iterator_algorithm Algorithm
 * The HeapIterator implements a K-way merge algorithm:
 * 1. **Initialization**: Insert the first element from each source iterator into a min-heap
 * 2. **Extraction**: Extract the minimum element from the heap
 * 3. **Advance**: Replace the extracted element with the next element from the same source
 * 4. **Repeat**: Continue until all sources are exhausted
 *
 * @section heap_iterator_usage Usage Examples
 * @subsection basic_merge Basic Merge
 * @code
 * std::vector<std::unique_ptr<BaseIterator>> sources;
 * sources.push_back(std::make_unique<SstIterator>(sst1, tranc_id));
 * sources.push_back(std::make_unique<SstIterator>(sst2, tranc_id));
 * sources.push_back(std::make_unique<MemTableIterator>(memtable, tranc_id));
 *
 * // Create heap iterator from sources
 * std::vector<SearchItem> initial_items;
 * for (size_t i = 0; i < sources.size(); ++i) {
 *     if (sources[i]->is_valid()) {
 *         auto [key, value] = sources[i]->operator*();
 *         initial_items.emplace_back(key, value, i, 0, sources[i]->get_tranc_id());
 *     }
 * }
 *
 * HeapIterator heap_iter(initial_items, max_tranc_id);
 * for (; heap_iter.is_valid(); ++heap_iter) {
 *     auto [key, value] = *heap_iter;
 *     // Process merged, sorted stream
 * }
 * @endcode
 *
 * @subsection compaction_usage Compaction Usage
 * @code
 * // During compaction, merge multiple SST iterators
 * std::vector<SstIterator> sst_iters;
 * for (auto sst : ssts_to_compact) {
 *     sst_iters.push_back(sst->begin(tranc_id));
 * }
 *
 * auto [merged_iter, merged_end] = SstIterator::merge_sst_iterator(sst_iters, tranc_id);
 * // merged_iter is internally a HeapIterator
 * @endcode
 *
 * @section heap_iterator_performance Performance
 * - **Time Complexity**: O(N log K) where N is total items, K is number of sources
 * - **Space Complexity**: O(K) for the priority queue
 * - **Cache Efficiency**: Good due to sequential access patterns
 * - **Memory Allocation**: Minimal, reuses SearchItem objects
 *
 * @section heap_iterator_transaction_support Transaction Support
 * - **Automatic Filtering**: Skips items with transaction ID > max_tranc_id
 * - **Version Selection**: Returns newest visible version for each key
 * - **Tombstone Handling**: Properly handles deleted items (empty values)
 *
 * @see SearchItem for the merge algorithm data structure
 * @see BaseIterator for the abstract interface
 * @see @ref lsm_iterators_page for comprehensive iterator documentation
 * @ingroup lsm_iterators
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