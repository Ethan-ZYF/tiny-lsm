#pragma once

#include <cstddef>
#include <functional>
#include <iostream>
#include <list>
#include <memory>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include "../iterator/iterator.h"
#include "../skiplist/skiplist.h"

/**
 * @file memtable.h
 * @brief MemTable class for TinyLSM, supporting in-memory write buffer and flush to SST.
 */

namespace tiny_lsm {

class BlockCache;
class SST;
class SSTBuilder;
class TranContext;

/**
 * @brief MemTable class for TinyLSM.
 *
 * MemTable is an in-memory write buffer that supports concurrent writes, batch operations,
 * and flushes to SSTable. It manages a current active SkipList and a list of frozen tables
 * waiting to be flushed.
 */
class MemTable {
  friend class TranContext;
  friend class HeapIterator;

 private:
  /**
   * @brief Insert or update a key-value pair (no lock version).
   * @param key Key
   * @param value Value
   * @param tranc_id Transaction id
   */
  void put_(const std::string& key, const std::string& value, uint64_t tranc_id);

  /**
   * @brief Get value from current and frozen tables (no lock version).
   * @param key Key
   * @param tranc_id Transaction id
   * @return SkipListIterator to the value
   */
  SkipListIterator get_(const std::string& key, uint64_t tranc_id);

  /**
   * @brief Get value from current table only (no lock version).
   */
  SkipListIterator cur_get_(const std::string& key, uint64_t tranc_id);

  /**
   * @brief Get value from frozen tables only (no lock version).
   */
  SkipListIterator frozen_get_(const std::string& key, uint64_t tranc_id);

  /**
   * @brief Remove a key (no lock version).
   */
  void remove_(const std::string& key, uint64_t tranc_id);
  /**
   * @brief Freeze the current table (no lock version).
   */
  void frozen_cur_table_();

 public:
  /**
   * @brief Construct a new MemTable.
   */
  MemTable();
  /**
   * @brief Destroy the MemTable.
   */
  ~MemTable();

  /**
   * @brief Insert or update a key-value pair.
   * @param key Key
   * @param value Value
   * @param tranc_id Transaction id
   */
  void put(const std::string& key, const std::string& value, uint64_t tranc_id);
  /**
   * @brief Batch insert or update key-value pairs.
   * @param kvs Vector of key-value pairs
   * @param tranc_id Transaction id
   */
  void put_batch(const std::vector<std::pair<std::string, std::string>>& kvs, uint64_t tranc_id);

  /**
   * @brief Get value for a key.
   * @param key Key
   * @param tranc_id Transaction id
   * @return SkipListIterator to the value
   */
  SkipListIterator get(const std::string& key, uint64_t tranc_id);
  /**
   * @brief Batch get values for keys.
   * @param keys Vector of keys
   * @param tranc_id Transaction id
   * @return Vector of (key, optional(value, tranc_id))
   */
  std::vector<std::pair<std::string, std::optional<std::pair<std::string, uint64_t>>>> get_batch(
      const std::vector<std::string>& keys, uint64_t tranc_id);
  /**
   * @brief Remove a key.
   * @param key Key
   * @param tranc_id Transaction id
   */
  void remove(const std::string& key, uint64_t tranc_id);
  /**
   * @brief Batch remove keys.
   * @param keys Vector of keys
   * @param tranc_id Transaction id
   */
  void remove_batch(const std::vector<std::string>& keys, uint64_t tranc_id);

  /**
   * @brief Clear the MemTable, removing all data.
   */
  void clear();
  /**
   * @brief Flush the last frozen table to SST.
   * @param builder SSTBuilder reference
   * @param sst_path Output SST file path
   * @param sst_id SST id
   * @param block_cache BlockCache pointer
   * @return Shared pointer to the created SST
   */
  std::shared_ptr<SST> flush_last(SSTBuilder& builder, std::string& sst_path, size_t sst_id,
                                  std::shared_ptr<BlockCache> block_cache);
  /**
   * @brief Freeze the current table (thread safe).
   */
  void frozen_cur_table();
  /**
   * @brief Get the size of the current table in bytes.
   * @return Size in bytes
   */
  size_t get_cur_size();
  /**
   * @brief Get the total size of frozen tables in bytes.
   * @return Size in bytes
   */
  size_t get_frozen_size();
  /**
   * @brief Get the total size of all tables in bytes.
   * @return Size in bytes
   */
  size_t get_total_size();
  /**
   * @brief Get the begin iterator for the MemTable.
   * @param tranc_id Transaction id
   * @return HeapIterator to the first element
   */
  HeapIterator begin(uint64_t tranc_id);
  /**
   * @brief Get an iterator for a prefix range.
   * @param preffix Prefix string
   * @param tranc_id Transaction id
   * @return HeapIterator for the prefix range
   */
  HeapIterator iters_preffix(const std::string& preffix, uint64_t tranc_id);

  /**
   * @brief Get a range of iterators that satisfy a monotonic predicate.
   * @param tranc_id Transaction id
   * @param predicate Monotonic predicate function
   * @return Optional pair of HeapIterators (begin, end)
   */
  std::optional<std::pair<HeapIterator, HeapIterator>> iters_monotony_predicate(
      uint64_t tranc_id, std::function<int(const std::string&)> predicate);

  /**
   * @brief Get the end iterator for the MemTable.
   * @return HeapIterator to the end
   */
  HeapIterator end();

 private:
  std::shared_ptr<SkipList> current_table;             ///< Current active SkipList
  std::list<std::shared_ptr<SkipList>> frozen_tables;  ///< List of frozen tables
  size_t frozen_bytes;                                 ///< Total bytes in frozen tables
  std::shared_mutex frozen_mtx;                        ///< Mutex for frozen tables
  std::shared_mutex cur_mtx;                           ///< Mutex for current table
};
}  // namespace tiny_lsm