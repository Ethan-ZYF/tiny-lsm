/**
 * @file level_iterator.h
 * @brief Level iterator implementation for TinyLSM
 * @author TinyLSM Development Team
 * @date Current development
 * @version 1.0
 *
 * This file defines the Level_Iterator class which provides iteration
 * over an entire LSM level, combining all SSTables in that level into
 * a unified view with proper transaction visibility and deduplication.
 *
 * @see @ref lsm_iterators_page for comprehensive iterator documentation
 * @ingroup lsm_iterators
 */

#pragma once
#include "../iterator/iterator.h"
#include <memory>
#include <optional>
#include <shared_mutex>

namespace tiny_lsm {

class LSMEngine;

/**
 * @class Level_Iterator
 * @brief An iterator that provides a unified view across all SSTables in an LSM level.
 *
 * This iterator combines multiple SST iterators from the same level into a single
 * sorted stream, handling key deduplication and transaction visibility. It is
 * particularly useful for full level scans and range queries within a specific level.
 *
 * @section level_iterator_design Design
 * The Level_Iterator maintains a collection of SST iterators and provides:
 * - **Unified View**: Single iterator interface over multiple SSTs
 * - **Deduplication**: Automatically handles duplicate keys across SSTs
 * - **Transaction Visibility**: Respects MVCC transaction isolation
 * - **Efficient Seeking**: Optimized for both sequential and random access
 *
 * @section level_iterator_usage Usage Examples
 * @subsection level_scan Level Scan
 * @code
 * auto level_iter = Level_Iterator(engine, tranc_id);
 * for (; level_iter.is_valid(); ++level_iter) {
 *     auto [key, value] = *level_iter;
 *     // Process key-value pair from this level
 * }
 * @endcode
 *
 * @subsection range_query Range Query within Level
 * @code
 * auto level_iter = Level_Iterator(engine, tranc_id);
 * // Seek to start of range
 * // Process keys within specific range
 * while (level_iter.is_valid() && key_in_range(current_key)) {
 *     auto [key, value] = *level_iter;
 *     // Process key in range
 *     ++level_iter;
 * }
 * @endcode
 *
 * @section level_iterator_performance Performance
 * - **Sequential Access**: O(N) where N is total items in level
 * - **Random Seek**: O(log S) where S is number of SSTs in level
 * - **Memory Usage**: O(S) for storing SST iterators
 * - **Cache Efficiency**: Good due to sequential SST access
 *
 * @section level_iterator_transaction_support Transaction Support
 * - **Snapshot Isolation**: Provides consistent view for REPEATABLE_READ and above
 * - **Version Selection**: Automatically selects newest visible version
 * - **Tombstone Handling**: Properly skips deleted items
 *
 * @see BaseIterator for the abstract interface
 * @see SstIterator for individual SST traversal
 * @see @ref lsm_iterators_page for comprehensive iterator documentation
 * @ingroup lsm_iterators
 */
class Level_Iterator : public BaseIterator {
public:
  Level_Iterator() = default;
  Level_Iterator(std::shared_ptr<LSMEngine> engine_, uint64_t max_tranc_id);

  virtual BaseIterator &operator++() override;
  virtual bool operator==(const BaseIterator &other) const override;
  virtual bool operator!=(const BaseIterator &other) const override;
  virtual value_type operator*() const override;
  virtual IteratorType get_type() const override;
  virtual uint64_t get_tranc_id() const override;
  virtual bool is_end() const override;
  virtual bool is_valid() const override;

  BaseIterator::pointer operator->() const;

private:
  std::shared_ptr<LSMEngine> engine_;
  std::vector<std::shared_ptr<BaseIterator>> iter_vec;
  size_t cur_idx_;
  uint64_t max_tranc_id_;
  mutable std::optional<value_type> cached_value; // 缓存当前值
  std::shared_lock<std::shared_mutex> rlock_;

private:
  void update_current() const;
  std::pair<size_t, std::string> get_min_key_idx() const;
  void skip_key(const std::string &key);
};
} // namespace tiny_lsm
