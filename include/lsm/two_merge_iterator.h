/**
 * @file two_merge_iterator.h
 * @brief Two-way merge iterator implementation for TinyLSM
 * @author TinyLSM Development Team
 * @date Current development
 * @version 1.0
 *
 * This file defines the TwoMergeIterator class which efficiently merges
 * two sorted iterators into a single sorted stream. This is particularly
 * useful for L0-L1 compaction where we need to merge a small number of
 * L0 SSTs with L1 SSTs.
 *
 * @see @ref lsm_iterators_page for comprehensive iterator documentation
 * @ingroup lsm_iterators
 */

#pragma once

#include "../iterator/iterator.h"
#include "../sst/sst_iterator.h"

#include <memory>

namespace tiny_lsm {

/**
 * @class TwoMergeIterator
 * @brief A specialized iterator for merging exactly two sorted iterators.
 *
 * This iterator efficiently combines two sorted streams of key-value pairs
 * into a single sorted stream. It is particularly optimized for scenarios
 * where exactly two iterators need to be merged, such as L0-L1 compaction
 * or combining MemTable with L0 data.
 *
 * @section two_merge_algorithm Algorithm
 * The TwoMergeIterator implements an efficient two-way merge:
 * 1. **Comparison**: Compare current elements from both iterators
 * 2. **Selection**: Choose the smaller key (or newer version for same key)
 * 3. **Advance**: Advance the iterator that provided the selected element
 * 4. **Repeat**: Continue until both iterators are exhausted
 *
 * @section two_merge_usage Usage Examples
 * @subsection l0_l1_merge L0-L1 Compaction
 * @code
 * // Create iterators for L0 and L1
 * auto l0_iter = std::make_shared<HeapIterator>(l0_items, tranc_id);
 * auto l1_iter = std::make_shared<ConcactIterator>(l1_ssts, tranc_id);
 *
 * // Merge them
 * TwoMergeIterator merged_iter(l0_iter, l1_iter, tranc_id);
 *
 * while (merged_iter.is_valid()) {
 *     auto [key, value] = *merged_iter;
 *     // Process merged key-value pair
 *     ++merged_iter;
 * }
 * @endcode
 *
 * @subsection memtable_sst_merge MemTable-SST Merge
 * @code
 * // Combine MemTable with SST data
 * auto memtable_iter = std::make_shared<MemTableIterator>(memtable, tranc_id);
 * auto sst_iter = std::make_shared<SstIterator>(sst, tranc_id);
 *
 * TwoMergeIterator combined_iter(memtable_iter, sst_iter, tranc_id);
 * // Process combined view of memory and disk data
 * @endcode
 *
 * @section two_merge_performance Performance
 * - **Time Complexity**: O(N) where N is total number of items
 * - **Space Complexity**: O(1) - only stores current positions
 * - **Cache Efficiency**: Excellent due to sequential access
 * - **CPU Efficiency**: Minimal overhead, direct comparisons
 *
 * @section two_merge_transaction_support Transaction Support
 * - **Automatic Filtering**: Handles transaction visibility automatically
 * - **Version Selection**: Chooses newest visible version for duplicate keys
 * - **Tombstone Handling**: Properly merges deletion markers
 *
 * @see BaseIterator for the abstract interface
 * @see HeapIterator for K-way merge operations
 * @see @ref lsm_iterators_page for comprehensive iterator documentation
 * @ingroup lsm_iterators
 */
class TwoMergeIterator : public BaseIterator {
private:
  std::shared_ptr<BaseIterator> it_a;
  std::shared_ptr<BaseIterator> it_b;
  bool choose_a = false;
  mutable std::shared_ptr<value_type> current; // 用于存储当前元素
  uint64_t max_tranc_id_ = 0;

  void update_current() const;

public:
  TwoMergeIterator();
  TwoMergeIterator(std::shared_ptr<BaseIterator> it_a,
                   std::shared_ptr<BaseIterator> it_b, uint64_t max_tranc_id);
  bool choose_it_a();
  // 跳过当前不可见事务的id (如果开启了事务功能)
  void skip_by_tranc_id();
  void skip_it_b();

  virtual BaseIterator &operator++() override;
  virtual bool operator==(const BaseIterator &other) const override;
  virtual bool operator!=(const BaseIterator &other) const override;
  virtual value_type operator*() const override;
  virtual IteratorType get_type() const override;
  virtual uint64_t get_tranc_id() const override;
  virtual bool is_end() const override;
  virtual bool is_valid() const override;

  pointer operator->() const;
};
} // namespace tiny_lsm