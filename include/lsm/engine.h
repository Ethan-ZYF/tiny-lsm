/**
 * @file engine.h
 * @brief LSM (Log-Structured Merge) tree storage engine implementation
 *
 * This file contains the main LSM storage engine classes that provide
 * key-value storage functionality with ACID transaction support.
 */

#pragma once

#include <cstddef>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "../memtable/memtable.h"
#include "../sst/sst.h"
#include "compact.h"
#include "transaction.h"
#include "two_merge_iterator.h"

namespace tiny_lsm {

class Level_Iterator;

/**
 * @class LSMEngine
 * @brief Core LSM storage engine implementation
 *
 * The LSMEngine class implements the core functionality of the Log-Structured
 * Merge tree storage engine, including memory tables, SST files, compaction,
 * and transaction support.
 */
class LSMEngine : public std::enable_shared_from_this<LSMEngine> {
 public:
  std::string data_dir;                                   ///< Directory path for storing data files
  MemTable memtable;                                      ///< In-memory write buffer
  std::map<size_t, std::deque<size_t>> level_sst_ids;     ///< SST file IDs organized by level
  std::unordered_map<size_t, std::shared_ptr<SST>> ssts;  ///< Map of SST file IDs to SST objects
  std::shared_mutex ssts_mtx;                             ///< Mutex for thread-safe SST access
  std::shared_ptr<BlockCache> block_cache;                ///< Block cache for performance optimization
  std::weak_ptr<TranManager> tran_manager;                ///< Transaction manager reference
  size_t next_sst_id = 0;                                 ///< Next available SST file ID
  size_t cur_max_level = 0;                               ///< Current maximum level number

 public:
  /**
   * @brief Construct a new LSMEngine object
   * @param path Directory path for storing data files
   */
  LSMEngine(std::string path);

  /**
   * @brief Destroy the LSMEngine object
   */
  ~LSMEngine();

  /**
   * @brief Get a key-value pair from the LSM tree
   * @param key Key to search for
   * @param tranc_id Transaction ID for visibility checks
   * @return Optional pair containing value and transaction ID if found
   */
  std::optional<std::pair<std::string, uint64_t>> get(const std::string& key, uint64_t tranc_id);

  /**
   * @brief Get multiple key-value pairs in batch
   * @param keys Vector of keys to search for
   * @param tranc_id Transaction ID for visibility checks
   * @return Vector of pairs containing key and optional value with transaction ID
   */
  std::vector<std::pair<std::string, std::optional<std::pair<std::string, uint64_t>>>> get_batch(
      const std::vector<std::string>& keys, uint64_t tranc_id);

  /**
   * @brief Get a value from SST files only (skip memtable)
   * @param key Key to search for
   * @param tranc_id Transaction ID for visibility checks
   * @return Optional pair containing value and transaction ID if found
   */
  std::optional<std::pair<std::string, uint64_t>> sst_get_(const std::string& key, uint64_t tranc_id);

  /**
   * @brief Insert or update a key-value pair
   * @param key Key to insert/update
   * @param value Value to store
   * @param tranc_id Transaction ID for the operation
   * @return Maximum transaction ID of SSTs if flush was triggered, 0 otherwise
   */
  uint64_t put(const std::string& key, const std::string& value, uint64_t tranc_id);

  uint64_t put_batch(const std::vector<std::pair<std::string, std::string>>& kvs, uint64_t tranc_id);

  uint64_t remove(const std::string& key, uint64_t tranc_id);
  uint64_t remove_batch(const std::vector<std::string>& keys, uint64_t tranc_id);
  void clear();
  uint64_t flush();

  std::string get_sst_path(size_t sst_id, size_t target_level);

  std::optional<std::pair<TwoMergeIterator, TwoMergeIterator>> lsm_iters_monotony_predicate(
      uint64_t tranc_id, std::function<int(const std::string&)> predicate);

  Level_Iterator begin(uint64_t tranc_id);
  Level_Iterator end();

  static size_t get_sst_size(size_t level);

  void set_tran_manager(std::shared_ptr<TranManager> tran_manager);

 private:
  void full_compact(size_t src_level);
  std::vector<std::shared_ptr<SST>> full_l0_l1_compact(std::vector<size_t>& l0_ids, std::vector<size_t>& l1_ids);

  std::vector<std::shared_ptr<SST>> full_common_compact(std::vector<size_t>& lx_ids, std::vector<size_t>& ly_ids,
                                                        size_t level_y);

  std::vector<std::shared_ptr<SST>> gen_sst_from_iter(BaseIterator& iter, size_t target_sst_size, size_t target_level);
};

class LSM {
 private:
  std::shared_ptr<LSMEngine> engine;
  std::shared_ptr<TranManager> tran_manager_;

 public:
  LSM(std::string path);
  ~LSM();

  std::optional<std::string> get(const std::string& key);
  std::vector<std::pair<std::string, std::optional<std::string>>> get_batch(const std::vector<std::string>& keys);

  void put(const std::string& key, const std::string& value);
  void put_batch(const std::vector<std::pair<std::string, std::string>>& kvs);

  void remove(const std::string& key);
  void remove_batch(const std::vector<std::string>& keys);

  using LSMIterator = Level_Iterator;
  LSMIterator begin(uint64_t tranc_id);
  LSMIterator end();
  std::optional<std::pair<TwoMergeIterator, TwoMergeIterator>> lsm_iters_monotony_predicate(
      uint64_t tranc_id, std::function<int(const std::string&)> predicate);
  void clear();
  void flush();
  void flush_all();

  // 开启一个事务
  std::shared_ptr<TranContext> begin_tran(const IsolationLevel& isolation_level);

  // 重设日志级别
  void set_log_level(const std::string& level);
};
}  // namespace tiny_lsm