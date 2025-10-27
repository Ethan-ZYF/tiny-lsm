/**
 * @file wal.h
 * @brief Write-Ahead Log (WAL) implementation for LSM-Tree
 * @details Provides durable logging of write operations with buffer management
 *          and automatic cleanup of old log files
 */

#include "../utils/files.h"
#include "record.h"
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace tiny_lsm {

/**
 * @class WAL
 * @brief Write-Ahead Log for durable write operations
 * @details Implements a write-ahead log with buffered writes, automatic flushing,
 *          and cleanup of old log files based on transaction completion
 */
class WAL {
public:
  /**
   * @brief Constructor for WAL
   * @param log_dir Directory for log files
   * @param buffer_size Size of internal buffer
   * @param max_finished_tranc_id Maximum finished transaction ID for cleanup
   * @param clean_interval Interval for cleanup operations
   * @param file_size_limit Maximum size for individual log files
   */
  WAL(const std::string &log_dir, size_t buffer_size,
      uint64_t max_finished_tranc_id, uint64_t clean_interval,
      uint64_t file_size_limit);

  /**
   * @brief Destructor for WAL
   */
  ~WAL();

  /**
   * @brief Recover data from WAL files
   * @param log_dir Directory containing log files
   * @param max_finished_tranc_id Maximum finished transaction ID
   * @return Map of transaction IDs to their records
   */
  static std::map<uint64_t, std::vector<Record>>
  recover(const std::string &log_dir, uint64_t max_finished_tranc_id);

  /**
   * @brief Add records to buffer
   * @param records Vector of records to log
   * @param force_flush Whether to force immediate flush (default: false)
   */
  void log(const std::vector<Record> &records, bool force_flush = false);

  /**
   * @brief Flush buffer to WAL file
   */
  void flush();

private:
  /**
   * @brief Background cleaner thread function
   * @details Periodically cleans up old log files based on transaction completion
   */
  void cleaner();

protected:
  std::string active_log_path_;  ///< Path to active log file
  FileObj log_file_;             ///< Current log file object
  size_t file_size_limit_;       ///< Maximum size for individual log files
  std::mutex mutex_;             ///< Mutex for thread safety
  std::vector<Record> log_buffer_;  ///< Buffer for pending log records
  size_t buffer_size_;           ///< Size of internal buffer
  std::thread cleaner_thread_;   ///< Background cleaner thread
  uint64_t max_finished_tranc_id_;  ///< Maximum finished transaction ID
  uint64_t clean_interval_;      ///< Interval for cleanup operations
};
} // namespace tiny_lsm