#pragma once

/**
 * @file memtable.h
 * @brief In-memory write buffer for LSM-Tree storage engine
 * @details Implements a write buffer using skip lists with support for
 *          concurrent reads, frozen tables, and transaction visibility
 */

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

namespace tiny_lsm {

class BlockCache;
class SST;
class SSTBuilder;
class TranContext;

/**
 * @class MemTable
 * @brief In-memory write buffer using skip lists
 * @details Manages active and frozen skip list tables with transaction support
 *          for the LSM-Tree storage engine
 */
class MemTable {
  friend class TranContext;
  friend class HeapIterator;

 private:
  /**
   * @brief Internal put operation (no lock version)
   * @param key Key to insert/update
   * @param value Value to store
   * @param tranc_id Transaction ID
   */
  void put_(const std::string& key, const std::string& value, uint64_t tranc_id);

  /**
   * @brief Internal get operation (no lock version)
   * @param key Key to search for
   * @param tranc_id Transaction ID for visibility
   * @return Iterator pointing to found node or end iterator
   */
  SkipListIterator get_(const std::string& key, uint64_t tranc_id);

  /**
   * @brief Get from current active table (no lock version)
   * @param key Key to search for
   * @param tranc_id Transaction ID for visibility
   * @return Iterator pointing to found node or end iterator
   */
  SkipListIterator cur_get_(const std::string& key, uint64_t tranc_id);

  /**
   * @brief Get from frozen tables (no lock version)
   * @param key Key to search for
   * @param tranc_id Transaction ID for visibility
   * @return Iterator pointing to found node or end iterator
   */
  SkipListIterator frozen_get_(const std::string& key, uint64_t tranc_id);

  /**
   * @brief Internal remove operation (no lock version)
   * @param key Key to remove
   * @param tranc_id Transaction ID
   */
  void remove_(const std::string& key, uint64_t tranc_id);

  /**
   * @brief Freeze current active table (no lock version)
   * @note _ suffix indicates no-lock version
   */
  void frozen_cur_table_();

 public:
  /**
   * @brief Constructor for MemTable
   */
  MemTable();

  /**
   * @brief Destructor for MemTable
   */
  ~MemTable();

  /**
   * @brief Insert or update key-value pair
   * @param key Key to insert/update
   * @param value Value to store
   * @param tranc_id Transaction ID
   */
  void put(const std::string& key, const std::string& value, uint64_t tranc_id);

  /**
   * @brief Batch insert key-value pairs
   * @param kvs Vector of key-value pairs
   * @param tranc_id Transaction ID
   */
  void put_batch(const std::vector<std::pair<std::string, std::string>>& kvs, uint64_t tranc_id);

  /**
   * @brief Get value by key
   * @param key Key to search for
   * @param tranc_id Transaction ID for visibility
   * @return Iterator pointing to found node or end iterator
   */
  SkipListIterator get(const std::string& key, uint64_t tranc_id);

  /**
   * @brief Batch get values by keys
   * @param keys Vector of keys to search for
   * @param tranc_id Transaction ID for visibility
   * @return Vector of pairs containing key and optional (value, transaction_id)
   */
  std::vector<std::pair<std::string, std::optional<std::pair<std::string, uint64_t>>>> get_batch(
      const std::vector<std::string>& keys, uint64_t tranc_id);

  /**
   * @brief Remove key-value pair
   * @param key Key to remove
   * @param tranc_id Transaction ID
   */
  void remove(const std::string& key, uint64_t tranc_id);

  /**
   * @brief Batch remove keys
   * @param keys Vector of keys to remove
   * @param tranc_id Transaction ID
   */
  void remove_batch(const std::vector<std::string>& keys, uint64_t tranc_id);

  /**
   * @brief Clear all data from MemTable
   */
  void clear();

  /**
   * @brief Flush the last frozen table to SST
   * @param builder SST builder for construction
   * @param sst_path Path for SST file
   * @param sst_id Unique SST identifier
   * @param flushed_tranc_ids Vector to store flushed transaction IDs
   * @param block_cache Block cache for performance
   * @return Shared pointer to built SST
   */
  std::shared_ptr<SST> flush_last(SSTBuilder& builder, std::string& sst_path, size_t sst_id,
                                  std::vector<uint64_t>& flushed_tranc_ids, std::shared_ptr<BlockCache> block_cache);

  /**
   * @brief Freeze current active table
   */
  void frozen_cur_table();

  /**
   * @brief Get size of current active table
   * @return Size in bytes
   */
  size_t get_cur_size();

  /**
   * @brief Get total size of frozen tables
   * @return Size in bytes
   */
  size_t get_frozen_size();

  /**
   * @brief Get total size of all tables
   * @return Size in bytes
   */
  size_t get_total_size();

  /**
   * @brief Get begin iterator
   * @param tranc_id Transaction ID for visibility
   * @return Heap iterator pointing to first element
   */
  HeapIterator begin(uint64_t tranc_id);

  /**
   * @brief Get iterators for prefix matching
   * @param preffix Prefix to match
   * @param tranc_id Transaction ID for visibility
   * @return Heap iterator pointing to first matching element
   */
  HeapIterator iters_preffix(const std::string& preffix, uint64_t tranc_id);

  /**
   * @brief Get iterators based on predicate function
   * @param tranc_id Transaction ID for visibility
   * @param predicate Function to filter elements
   * @return Optional pair of iterators (begin, end)
   */
  std::optional<std::pair<HeapIterator, HeapIterator>> iters_monotony_predicate(
      uint64_t tranc_id, std::function<int(const std::string&)> predicate);

  /**
   * @brief Get end iterator
   * @return Heap iterator pointing past the last element
   */
  HeapIterator end();

 private:
  std::shared_ptr<SkipList> current_table;  ///< Current active skip list table
  std::list<std::shared_ptr<SkipList>> frozen_tables;  ///< List of frozen skip list tables
  size_t frozen_bytes;  ///< Total size of frozen tables in bytes
  std::shared_mutex frozen_mtx;  ///< Lock for frozen tables
  std::shared_mutex cur_mtx;     ///< Lock for current active table
};
}  // namespace tiny_lsm