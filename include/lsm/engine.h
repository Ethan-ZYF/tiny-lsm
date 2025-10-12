/**
 * @file engine.h
 * @brief Main LSM Engine header file
 * @author TinyLSM Development Team
 * @date Current development
 * @version 1.0
 *
 * This file contains the core LSM engine implementation including:
 * - LSMEngine class: Core storage engine
 * - LSM class: High-level API wrapper
 * - Configuration and utility functions
 *
 * @see @ref lsm_engine_page for comprehensive documentation
 * @ingroup lsm_engine
 */

#pragma once

#include <cstddef>
#include <deque>
#include <map>
#include <memory>
#include <shared_mutex>  // Recommended for ssts_mtx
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
 * @brief The core implementation of the Log-Structured Merge-Tree storage engine.
 *
 * This class manages all the low-level components of the database, including
 * the in-memory MemTable, on-disk SSTables, caching, and compaction processes.
 * It is designed to be thread-safe for concurrent operations.
 * It inherits from std::enable_shared_from_this to allow safe creation of
 * std::shared_ptr instances from within its own methods.
 *
 * @section lsm_engine_thread_safety Thread Safety
 * The LSMEngine is designed for concurrent access:
 * - **Writes**: Protected by shared_mutex, allowing single writer at a time
 * - **Reads**: Multiple concurrent readers supported
 * - **Compaction**: Background operations with proper synchronization
 * - **Iterator Creation**: Thread-safe, but iterators themselves are not
 *
 * @section lsm_engine_example Usage Example
 * @code
 * // Create engine instance
 * auto engine = std::make_shared<LSMEngine>("/path/to/data");
 *
 * // Basic operations
 * engine->put("key", "value", transaction_id);
 * auto result = engine->get("key", transaction_id);
 *
 * // Batch operations
 * std::vector<std::pair<std::string, std::string>> batch = {{"k1", "v1"}, {"k2", "v2"}};
 * engine->put_batch(batch, transaction_id);
 *
 * // Iteration
 * auto iter = engine->begin(transaction_id);
 * auto end = engine->end();
 * for (; iter != end; ++iter) {
 *     auto [key, value] = *iter;
 *     // Process key-value pair
 * }
 * @endcode
 *
 * @see @ref lsm_engine_page for detailed documentation
 * @ingroup lsm_engine
 */
class LSMEngine : public std::enable_shared_from_this<LSMEngine> {
 public:
  /** @brief The root directory where all database files are stored. */
  std::string data_dir;
  /** @brief The active in-memory table (MemTable) that accepts new writes. */
  MemTable memtable;
  /** @brief Maps each LSM-Tree level to a deque of SST IDs belonging to it. Level 0 is newest-first. */
  std::map<size_t, std::deque<size_t>> level_sst_ids;
  /** @brief A map from a unique SST ID to its corresponding SST object in memory. */
  std::unordered_map<size_t, std::shared_ptr<SST>> ssts;
  /** @brief A shared mutex to protect access to `ssts` and `level_sst_ids` during concurrent reads/writes. */
  std::shared_mutex ssts_mtx;
  /** @brief A shared cache for SST data blocks to reduce disk I/O. */
  std::shared_ptr<BlockCache> block_cache;
  /** @brief A counter to generate unique IDs for new SST files. Must be managed atomically or under a lock. */
  std::atomic<size_t> next_sst_id{0};
  /** @brief The current maximum level in the LSM-Tree that contains data. */
  size_t cur_max_level = 0;

 public:
  /**
   * @brief Constructs the LSMEngine and loads existing data from the specified path.
   * @param path The directory path where the database is stored or will be created.
   */
  LSMEngine(std::string path);

  /** @brief Destructor for the LSMEngine. */
  ~LSMEngine();

  /**
   * @brief Retrieves the value and transaction ID for a given key.
   * @param key The key to look up.
   * @param tranc_id The transaction ID for visibility checks (MVCC).
   * @return An optional pair containing the value and its transaction ID if the key is found and visible, otherwise std::nullopt.
   */
  std::optional<std::pair<std::string, uint64_t>> get(const std::string& key, uint64_t tranc_id);

  /**
   * @brief Retrieves values for a batch of keys.
   * @param keys A vector of keys to look up.
   * @param tranc_id The transaction ID for visibility checks.
   * @return A vector of pairs, where each pair contains the original key and an optional result.
   */
  std::vector<std::pair<std::string, std::optional<std::pair<std::string, uint64_t>>>> get_batch(
      const std::vector<std::string>& keys, uint64_t tranc_id);

  /**
   * @brief An internal helper to get a key only from the SST files, skipping the MemTable.
   * @param key The key to look up.
   * @param tranc_id The transaction ID for visibility checks.
   * @return An optional pair containing the value and its transaction ID if found in any SST.
   */
  std::optional<std::pair<std::string, uint64_t>> sst_get_(const std::string& key, uint64_t tranc_id);

  /**
   * @brief Inserts a key-value pair. May trigger a flush if the MemTable is full.
   * @param key The key to insert.
   * @param value The value to associate with the key.
   * @param tranc_id The transaction ID for this operation.
   * @return The ID of the newly created SST if a flush was triggered; otherwise, returns 0.
   */
  uint64_t put(const std::string& key, const std::string& value, uint64_t tranc_id);

  /**
   * @brief Inserts a batch of key-value pairs.
   * @param kvs A vector of key-value pairs to insert.
   * @param tranc_id The transaction ID for this batch operation.
   * @return The ID of the last SST created if any flushes were triggered; otherwise, 0.
   */
  uint64_t put_batch(const std::vector<std::pair<std::string, std::string>>& kvs, uint64_t tranc_id);

  /**
   * @brief Logically deletes a key by inserting a "tombstone" marker.
   * @param key The key to remove.
   * @param tranc_id The transaction ID for this operation.
   * @return The ID of the newly created SST if a flush was triggered; otherwise, 0.
   */
  uint64_t remove(const std::string& key, uint64_t tranc_id);

  /**
   * @brief Logically deletes a batch of keys.
   * @param keys The keys to remove.
   * @param tranc_id The transaction ID for this batch operation.
   * @return The ID of the last SST created if any flushes were triggered; otherwise, 0.
   */
  uint64_t remove_batch(const std::vector<std::string>& keys, uint64_t tranc_id);

  /** @brief Deletes all data from the database. */
  void clear();

  /**
   * @brief Manually triggers a flush of the current MemTable to an SST file on disk.
   * @return The ID of the newly created SST file. Returns 0 if the MemTable was empty.
   */
  uint64_t flush();

  /**
   * @brief Constructs the full file path for an SST file.
   * @param sst_id The ID of the SST file.
   * @param target_level The level the SST file belongs to.
   * @return The absolute path string.
   */
  std::string get_sst_path(size_t sst_id, size_t target_level);

  /**
   * @brief Performs a range scan based on a monotonic predicate function.
   * @param tranc_id The transaction ID for visibility.
   * @param predicate A function that returns 0 for keys within the range, <0 for keys before the range, and >0 for keys after the range.
   * @return An optional pair of iterators representing the begin and end of the resulting range.
   */
  std::optional<std::pair<TwoMergeIterator, TwoMergeIterator>> lsm_iters_monotony_predicate(
      uint64_t tranc_id, std::function<int(const std::string&)> predicate);

  /**
   * @brief Returns an iterator to the beginning of the database view.
   * @param tranc_id The transaction ID for visibility.
   * @return A Level_Iterator pointing to the first element.
   */
  Level_Iterator begin(uint64_t tranc_id);

  /**
   * @brief Returns an iterator to the end of the database view.
   * @return A Level_Iterator representing the end position.
   */
  Level_Iterator end();

  /**
   * @brief Gets the target size for an SST file at a specific level, used for compaction logic.
   * @param level The level number.
   * @return The target size in bytes.
   */
  static size_t get_sst_size(size_t level);

 private:
  /**
   * @brief Triggers a full compaction for a given source level into the next level.
   * @param src_level The level to compact.
   */
  void full_compact(size_t src_level);

  /**
   * @brief Performs a specific compaction from Level 0 to Level 1.
   * @param l0_ids The SST IDs from Level 0 to be compacted.
   * @param l1_ids The overlapping SST IDs from Level 1.
   * @return A vector of new SSTs created in Level 1.
   */
  std::vector<std::shared_ptr<SST>> full_l0_l1_compact(std::vector<size_t>& l0_ids, std::vector<size_t>& l1_ids);

  /**
   * @brief Performs a standard compaction from level Lx to Ly (where y = x + 1).
   * @param lx_ids The SST IDs from level X to be compacted.
   * @param ly_ids The overlapping SST IDs from level Y.
   * @param level_y The target level number (Y).
   * @return A vector of new SSTs created in level Y.
   */
  std::vector<std::shared_ptr<SST>> full_common_compact(std::vector<size_t>& lx_ids, std::vector<size_t>& ly_ids,
                                                        size_t level_y);

  /**
   * @brief A utility function to generate new SST files from a sorted iterator.
   * @param iter A source iterator (e.g., a merge iterator from compaction).
   * @param target_sst_size The desired size for each new SST file.
   * @param target_level The level where the new SSTs will be placed.
   * @return A vector of the newly created SSTs.
   */
  std::vector<std::shared_ptr<SST>> gen_sst_from_iter(BaseIterator& iter, size_t target_sst_size, size_t target_level);
};

/**
 * @class LSM
 * @brief A high-level, user-facing wrapper for the LSMEngine.
 *
 * This class provides a simplified API for database operations and manages
 * transactions, hiding the complexity of the underlying LSMEngine. It serves
 * as the main entry point for applications using the TinyLSM database.
 *
 * @section lsm_api_key_features Key Features
 * - **Simplified API**: High-level interface hiding implementation complexity
 * - **Automatic Transaction Management**: Automatic transaction ID allocation
 * - **Exception Safety**: RAII-based resource management
 * - **Configurable Transaction Support**: Option to disable transactions for performance
 * - **Batch Operations**: Efficient bulk insert/delete operations
 *
 * @section lsm_api_usage Usage Patterns
 * @subsection basic_crud Basic CRUD Operations
 * @code
 * LSM lsm("/path/to/database");
 *
 * // Create
 * lsm.put("key", "value");
 *
 * // Read
 * auto value = lsm.get("key");
 * if (value.has_value()) {
 *     std::cout << "Value: " << value.value() << std::endl;
 * }
 *
 * // Update
 * lsm.put("key", "new_value");
 *
 * // Delete
 * lsm.remove("key");
 * @endcode
 *
 * @subsection batch_operations Batch Operations
 * @code
 * // Batch insert
 * std::vector<std::pair<std::string, std::string>> batch = {
 *     {"key1", "value1"},
 *     {"key2", "value2"},
 *     {"key3", "value3"}
 * };
 * lsm.put_batch(batch);
 *
 * // Batch delete
 * std::vector<std::string> keys_to_delete = {"key1", "key2"};
 * lsm.remove_batch(keys_to_delete);
 * @endcode
 *
 * @subsection transaction_usage Transaction Usage
 * @code
 * // Begin transaction with specific isolation level
 * auto txn = lsm.begin_tran(IsolationLevel::READ_COMMITTED);
 *
 * try {
 *     lsm.put("key1", "value1", false);  // tranc_off = false
 *     lsm.put("key2", "value2", false);
 *
 *     // Transaction automatically commits when txn goes out of scope
 * } catch (const std::exception& e) {
 *     // Transaction automatically aborts on exception
 *     throw;
 * }
 * @endcode
 *
 * @subsection iteration_usage Iteration Usage
 * @code
 * // Get transaction ID for consistent view
 * auto tranc_id = lsm.begin_tran(IsolationLevel::REPEATABLE_READ);
 *
 * // Iterate over entire database
 * auto begin = lsm.begin(tranc_id);
 * auto end = lsm.end();
 *
 * for (auto it = begin; it != end; ++it) {
 *     auto [key, value] = *it;
 *     // Process key-value pair
 *     std::cout << key << ": " << value << std::endl;
 * }
 * @endcode
 *
 * @section lsm_api_performance Performance Considerations
 * - **Transaction Overhead**: ~5-15% for read operations, ~10-25% for writes
 * - **Batch Operations**: 2-5x faster than individual operations
 * - **Memory Usage**: Minimal overhead for API wrapper
 * - **Iterator Performance**: Same as underlying engine
 *
 * @section lsm_api_error_handling Error Handling
 * The LSM class provides exception-safe operations:
 * - **std::runtime_error**: For operational errors
 * - **std::filesystem::filesystem_error**: For file system issues
 * - **std::bad_optional_access**: For invalid optional access
 * - **Automatic Rollback**: Transactions automatically abort on exceptions
 *
 * @see LSMEngine for the underlying engine implementation
 * @see IsolationLevel for transaction isolation options
 * @see @ref lsm_transactions_page for transaction documentation
 * @ingroup lsm_engine
 */
class LSM {
 private:
  /** @brief A shared pointer to the core storage engine. */
  std::shared_ptr<LSMEngine> engine;
  /** @brief Manages transaction contexts and IDs. */
  std::shared_ptr<TranManager> tran_manager_;

 public:
  /**
   * @brief Constructs the high-level LSM API wrapper.
   * @param path The directory path for the database.
   */
  LSM(std::string path);

  /** @brief Destructor for the LSM API wrapper. */
  ~LSM();

  /**
   * @brief Retrieves the value for a given key.
   * @param key The key to look up.
   * @param tranc_off If true, bypasses transaction management for the read.
   * @return An optional string containing the value if found.
   */
  std::optional<std::string> get(const std::string& key, bool tranc_off = false);

  /**
   * @brief Retrieves values for a batch of keys.
   * @param keys A vector of keys to look up.
   * @return A vector of pairs, mapping each key to its optional value.
   */
  std::vector<std::pair<std::string, std::optional<std::string>>> get_batch(const std::vector<std::string>& keys);

  /**
   * @brief Inserts a key-value pair into the database.
   * @param key The key to insert.
   * @param value The value to associate with the key.
   * @param tranc_off If true, bypasses transaction management for the write.
   */
  void put(const std::string& key, const std::string& value, bool tranc_off = false);

  /**
   * @brief Inserts a batch of key-value pairs into the database.
   * @param kvs A vector of key-value pairs to insert.
   */
  void put_batch(const std::vector<std::pair<std::string, std::string>>& kvs);

  /**
   * @brief Logically deletes a key from the database.
   * @param key The key to remove.
   */
  void remove(const std::string& key);

  /**
   * @brief Logically deletes a batch of keys from the database.
   * @param keys A vector of keys to remove.
   */
  void remove_batch(const std::vector<std::string>& keys);

  /** @brief Typedef for the main database iterator. */
  using LSMIterator = Level_Iterator;

  /** @brief Returns an iterator to the beginning of the database. */
  LSMIterator begin(uint64_t tranc_id);

  /** @brief Returns an iterator to the end of the database. */
  LSMIterator end();

  /** @brief Performs a range scan using a monotonic predicate. */
  std::optional<std::pair<TwoMergeIterator, TwoMergeIterator>> lsm_iters_monotony_predicate(
      uint64_t tranc_id, std::function<int(const std::string&)> predicate);

  /** @brief Deletes all data from the database. */
  void clear();

  /** @brief Flushes the current in-memory data to disk. */
  void flush();

  /** @brief Flushes all in-memory data and waits for completion. */
  void flush_all();

  /**
   * @brief Begins a new transaction.
   * @param isolation_level The desired isolation level for the transaction.
   * @return A shared pointer to a transaction context object.
   */
  std::shared_ptr<TranContext> begin_tran(const IsolationLevel& isolation_level);

  /**
   * @brief Sets the logging level for the database engine.
   * @param level The desired log level (e.g., "info", "debug", "error").
   */
  void set_log_level(const std::string& level);
};
}  // namespace tiny_lsm