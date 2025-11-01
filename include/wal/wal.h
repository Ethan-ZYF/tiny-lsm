/**
 * @file wal.h
 * @brief Write-Ahead Log (WAL) header file
 *
 * This file contains the declaration of the Write-Ahead Log class, which provides
 * durability for write operations in the LSM-Tree database. The WAL ensures
 * that all modifications are logged to disk before being applied to the
 * in-memory data structures, enabling crash recovery and maintaining ACID
 * properties for transactions.
 *
 * Key features:
 * - Write-ahead logging for crash recovery
 * - Batch write operations for improved performance
 * - Automatic log rotation and cleanup
 * - Transaction ID tracking for recovery
 * - Configurable buffer sizes and flush policies
 * - Background cleanup thread for maintenance
 *
 * The WAL implementation supports:
 * - Multiple log files with sequence-based naming
 * - Buffer management for write optimization
 * - Transaction ID-based cleanup and recovery
 * - Thread-safe operations with mutex protection
 * - Configurable file size limits and cleanup intervals
 */

#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "../utils/files.h"
#include "record.h"

namespace tiny_lsm {

/**
 * @class WAL
 * @brief Write-Ahead Log implementation for durability and crash recovery
 *
 * The WAL class implements write-ahead logging functionality for the LSM-Tree
 * storage engine. It provides durability guarantees by ensuring all write
 * operations are logged to disk before being applied to in-memory structures.
 * This enables crash recovery and maintains transaction atomicity.
 *
 * The WAL supports batch writes, configurable buffering, automatic log rotation,
 * and background cleanup of obsolete log files. It uses a sequence-based naming
 * scheme for log files and tracks transaction IDs to determine which operations
 * need to be recovered after a crash.
 *
 * Thread safety: All public methods are thread-safe using internal mutex protection.
 * The background cleanup thread runs independently and can be stopped gracefully.
 */
class WAL {
 public:
  /**
   * @brief Construct a new WAL instance
   *
   * @param log_dir Directory path for storing WAL files
   * @param buffer_size Size of the write buffer for batching operations
   * @param checkpoint_tranc_id Maximum transaction ID that has been checkpointed
   * @param clean_interval Interval in seconds for background cleanup operations
   * @param file_size_limit Maximum size in bytes for individual log files
   *
   * Initializes the WAL system with the specified configuration. Creates the
   * initial log file and starts the background cleanup thread. The checkpoint
   * transaction ID is used to determine which log files can be safely removed
   * during cleanup operations.
   */
  WAL(const std::string& log_dir, size_t buffer_size, uint64_t checkpoint_tranc_id, uint64_t clean_interval,
      uint64_t file_size_limit);

  /**
   * @brief Destroy the WAL instance
   *
   * Performs cleanup operations including flushing any pending writes,
   * stopping the background cleanup thread, closing log files, and
   * releasing allocated resources. Ensures all buffered data is persisted
   * before destruction.
   */
  ~WAL();

  /**
   * @brief Recover transaction records from WAL files
   *
   * @param log_dir Directory containing WAL files to recover
   * @param checkpoint_tranc_id Maximum transaction ID that has been checkpointed
   * @return Map of transaction IDs to their corresponding records that need recovery
   *
   * Static method that performs crash recovery by scanning WAL files and
   * identifying transactions that need to be replayed. Filters out transactions
   * that have already been checkpointed (based on checkpoint_tranc_id) and
   * returns only uncommitted transactions that require recovery processing.
   *
   * The recovery process scans all WAL files in sequence, parses transaction
   * records, and groups them by transaction ID for replay by the storage engine.
   */
  static std::map<uint64_t, std::vector<Record>> recover(const std::string& log_dir, uint64_t checkpoint_tranc_id);

  /**
   * @brief Log a batch of records to the write-ahead log
   *
   * @param records Vector of transaction records to log
   * @param force_flush Whether to force immediate flush to disk (default: false)
   *
   * Writes transaction records to the WAL for durability. Records are first
   * buffered in memory for performance. When the buffer reaches the configured
   * size limit or force_flush is true, the buffered records are written to
   * disk and the buffer is cleared.
   *
   * This method is thread-safe and provides durability guarantees when
   * force_flush is enabled, typically used during transaction commit.
   */
  void log(const std::vector<Record>& records, bool force_flush = false);

  /**
   * @brief Force flush of all pending writes to disk
   *
   * Ensures durability by flushing any buffered writes to disk immediately.
   * This method is typically called during transaction commit to guarantee
   * that all logged changes are persisted before the transaction is considered
   * committed. Blocks until the flush operation completes.
   */
  void flush();

  /**
   * @brief Update the checkpoint transaction ID
   *
   * @param checkpoint_tranc_id New checkpoint transaction ID
   *
   * Sets the maximum transaction ID that has been checkpointed (flushed to
   * SST files). This information is used by the background cleanup thread
   * to determine which log files can be safely removed, as their transactions
   * have been permanently persisted to the LSM-Tree structure.
   */
  void set_checkpoint_tranc_id(uint64_t checkpoint_tranc_id);

 private:
  /**
   * @brief Background cleanup thread function
   *
   * Runs continuously in a background thread, performing periodic maintenance
   * operations at the configured interval. Removes obsolete log files that
   * contain only transactions that have been checkpointed, manages disk space,
   * and updates internal metadata. The thread can be stopped gracefully by
   * setting the stop_cleaner_ flag.
   */
  void cleaner();

  /**
   * @brief Clean up obsolete WAL files
   *
   * Scans the log directory for WAL files and removes those that contain
   * only transactions with IDs less than or equal to the checkpoint
   * transaction ID. This prevents unlimited growth of log files while
   * maintaining the ability to recover uncommitted transactions.
   */
  void cleanWALFile();

  /**
   * @brief Reset to a new log file
   *
   * Creates a new log file when the current file reaches its size limit.
   * Increments the sequence number in the filename and initializes the
   * new file for writing. This implements log rotation to manage file sizes
   * and maintain write performance.
   */
  void reset_file();

 protected:
  std::string active_log_path_;     ///< Path to the currently active log file
  FileObj log_file_;                ///< File object for the active log file
  size_t file_size_limit_;          ///< Maximum size limit for individual log files
  std::mutex mutex_;                ///< Mutex for thread-safe operations
  std::vector<Record> log_buffer_;  ///< Buffer for batching write operations
  size_t buffer_size_;              ///< Size limit for the write buffer
  std::thread cleaner_thread_;      ///< Background cleanup thread
  uint64_t checkpoint_tranc_id_;    ///< Maximum checkpointed transaction ID
  std::atomic<bool> stop_cleaner_;  ///< Flag to stop the cleanup thread
  uint64_t clean_interval_;         ///< Interval in seconds for cleanup operations
};

}  // namespace tiny_lsm