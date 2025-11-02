/**
 * @file wal.cpp
 * @brief Write-Ahead Log (WAL) Implementation
 *
 * This file contains the implementation of the Write-Ahead Log, which provides
 * durability for write operations in the LSM-Tree database. The WAL ensures
 * that all modifications are logged to disk before being applied to the
 * in-memory data structures.
 *
 * Key features:
 * - Write-ahead logging for crash recovery
 * - Batch write operations for improved performance
 * - Automatic log rotation and cleanup
 * - Transaction ID tracking for recovery
 * - Configurable buffer sizes and flush policies
 *
 * The WAL implementation is currently a placeholder (TODO) for Lab 5.4 and 5.5,
 * with the basic structure defined but requiring implementation of the core
 * logging and recovery functionality.
 */

// src/wal/wal.cpp

#include "../../include/wal/wal.h"
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <vector>
#include "spdlog/spdlog.h"

namespace tiny_lsm {

/**
 * @brief Constructs a new WAL instance
 *
 * @param log_dir Directory path for storing WAL files
 * @param buffer_size Size of the write buffer
 * @param checkpoint_tranc_id Maximum transaction ID that has been completed
 * @param clean_interval Interval for cleaning up old log files
 * @param file_size_limit Maximum size for individual log files
 *
 * This constructor initializes the Write-Ahead Log system. Currently this is
 * a placeholder implementation (TODO Lab 5.4) that needs to be completed with:
 * - Log file creation and initialization
 * - Buffer management setup
 * - Transaction ID tracking initialization
 * - Cleanup thread setup
 *
 * The WAL should ensure durability by logging all write operations before
 * they are applied to the in-memory data structures.
 */
WAL::WAL(const std::string& log_dir, size_t buffer_size, uint64_t checkpoint_tranc_id, uint64_t clean_interval,
         uint64_t file_size_limit)
    : buffer_size_(buffer_size),
      checkpoint_tranc_id_(checkpoint_tranc_id),
      stop_cleaner_(false),
      clean_interval_(clean_interval),
      file_size_limit_(file_size_limit) {
  active_log_path_ = log_dir + "/wal.0";
  log_file_ = FileObj::open(active_log_path_, true);

  cleaner_thread_ = std::thread(&WAL::cleaner, this);
}

/**
 * @brief Destructor for WAL instance
 *
 * Performs cleanup operations including:
 * - Flushing any pending writes to disk
 * - Closing log files
 * - Stopping background threads
 * - Cleaning up allocated resources
 *
 * Currently a placeholder (TODO Lab 5.4) that needs implementation.
 */
WAL::~WAL() {
  log({}, true);
  {
    std::lock_guard<std::mutex> lock(mutex_);
    stop_cleaner_ = true;
  }

  if (cleaner_thread_.joinable()) {
    cleaner_thread_.join();
  }
  log_file_.sync();
}

/**
 * @brief Recovers transaction records from WAL files
 *
 * @param log_dir Directory containing WAL files to recover
 * @param max_flushed_tranc_id Maximum transaction ID that has been flushed to SST files
 * @return Map of transaction IDs to their corresponding records
 *
 * This method performs crash recovery by reading WAL files and identifying
 * transactions that need to be replayed. It filters out transactions that
 * have already been flushed to SST files (based on max_flushed_tranc_id)
 * and returns only the uncommitted transactions that need recovery.
 *
 * The recovery process:
 * 1. Scans the log directory for WAL files
 * 2. Parses transaction records from log files
 * 3. Filters out already-flushed transactions
 * 4. Returns transactions that need to be replayed
 *
 * Currently a placeholder (TODO Lab 5.5) that needs implementation.
 */
std::map<uint64_t, std::vector<Record>> WAL::recover(const std::string& log_dir, uint64_t checkpoint_tranc_id) {
  std::map<uint64_t, std::vector<Record>> tranc_records{};

  // 引擎启动时判断
  if (!std::filesystem::exists(log_dir)) {
    return tranc_records;
  }

  // 遍历log_dir下的所有文件
  std::vector<std::string> wal_paths;
  for (const auto& entry : std::filesystem::directory_iterator(log_dir)) {
    if (entry.is_regular_file()) {
      // 获取/符号后的文件名
      std::string filename = entry.path().filename().string();
      if (filename.substr(0, 4) != "wal.") {
        continue;
      }

      wal_paths.push_back(entry.path().string());
    }
  }

  // 按照seq升序排序
  std::sort(wal_paths.begin(), wal_paths.end(), [](const std::string& a, const std::string& b) {
    auto a_seq_str = a.substr(a.find_last_of(".") + 1);
    auto b_seq_str = b.substr(b.find_last_of(".") + 1);
    return std::stoi(a_seq_str) < std::stoi(b_seq_str);
  });

  // 读取所有的记录
  for (const auto& wal_path : wal_paths) {
    try {
      auto wal_file = FileObj::open(wal_path, false);
      auto wal_records_slice = wal_file.read_to_slice(0, wal_file.size());
      auto records = Record::decode(wal_records_slice);
      for (const auto& record : records) {
        if (record.getTrancId() > checkpoint_tranc_id) {
          // 如果记录的 tranc_id 大于 checkpoint_tranc_id, 才需要尝试恢复
          tranc_records[record.getTrancId()].push_back(record);
        }
      }
    } catch (const std::exception& e) {
      spdlog::error("WAL::recover - failed to read WAL file '{}': {}. Skipping.", wal_path, e.what());
      continue;
    }
  }

  return tranc_records;
}

/**
 * @brief Update the checkpoint transaction ID
 *
 * @param checkpoint_tranc_id New checkpoint transaction ID
 *
 * Thread-safe method to update the checkpoint transaction ID. This ID is used
 * by the cleanup thread to determine which WAL files can be safely removed.
 * Only transactions with IDs greater than the checkpoint ID need to be retained
 * for recovery purposes.
 */
void WAL::set_checkpoint_tranc_id(uint64_t checkpoint_tranc_id) {
  std::lock_guard<std::mutex> lock(mutex_);
  checkpoint_tranc_id_ = checkpoint_tranc_id;
}

/**
 * @brief Logs a batch of records to the write-ahead log
 *
 * @param records Vector of records to log
 * @param force_flush Whether to force immediate flush to disk
 *
 * This method writes transaction records to the WAL for durability:
 * 1. Serializes the records into the log format
 * 2. Writes to the current log file
 * 3. Updates internal state and transaction tracking
 * 4. Optionally forces flush to disk based on policy
 *
 * The force_flush parameter is typically used during transaction commit
 * to ensure durability, while regular operations may use buffered writes
 * for better performance.
 *
 * Currently a placeholder (TODO Lab 5.4) that needs implementation.
 */

void WAL::log(const std::vector<Record>& records, bool force_flush) {
  std::unique_lock<std::mutex> lock(mutex_);

  // 将 records 的所有记录添加到 log_buffer_
  for (const auto& record : records) {
    log_buffer_.push_back(record);
  }

  if (log_buffer_.size() < buffer_size_ && !force_flush) {
    // 如果 log_buffer_ 的大小小于 buffer_size_ 且 force_flush 为 false,
    // 不进行写入
    return;
  }

  // 否则写入 wal 文件
  auto pre_buffer = std::move(log_buffer_);
  for (const auto& record : pre_buffer) {
    std::vector<uint8_t> encoded_record = record.encode();
    log_file_.append(encoded_record);
  }
  if (!log_file_.sync()) {
    // 确保日志立即写入磁盘
    throw std::runtime_error("Failed to sync WAL file");
  }

  auto cur_file_size = log_file_.size();
  if (cur_file_size > file_size_limit_) {
    reset_file();
  }
}

/**
 * @brief Forces flush of all pending writes to disk
 *
 * This method ensures durability by flushing any buffered writes to disk.
 * It is typically called during transaction commit to guarantee that all
 * logged changes are persisted before the transaction is considered committed.
 *
 * The implementation depends on whether the WAL uses:
 * - Buffered writes (requires explicit flush)
 * - Direct I/O (flush may be no-op)
 * - Asynchronous writes (requires synchronization)
 *
 * Currently a placeholder (TODO Lab 5.4) that needs implementation.
 */
/**
 * @brief Force flush of all pending writes to disk
 *
 * Ensures durability by flushing any buffered writes to disk immediately.
 * This method is typically called during transaction commit to guarantee
 * that all logged changes are persisted before the transaction is considered
 * committed. Blocks until the flush operation completes.
 *
 * Implementation note: This method currently provides the basic structure
 * but may need additional implementation for complete flush functionality
 * depending on the underlying file system and buffering strategy.
 */
void WAL::flush() {
  std::lock_guard<std::mutex> lock(mutex_);
}

/**
 * @brief Background cleanup thread for WAL maintenance
 *
 * This method runs in a background thread and performs periodic maintenance:
 * - Removes old log files that are no longer needed for recovery
 * - Rotates log files when they reach size limits
 * - Manages disk space by cleaning up obsolete WAL segments
 * - Updates internal metadata and tracking information
 *
 * The cleanup process ensures that the WAL doesn't grow indefinitely
 * while maintaining the ability to recover from crashes.
 *
 * Currently a placeholder (TODO Lab 5.4) that needs implementation.
 */
void WAL::cleaner() {
  while (true) {
    {
      // 睡眠 clean_interval_ s
      std::this_thread::sleep_for(std::chrono::seconds(clean_interval_));
      if (stop_cleaner_) {
        break;
      }
      cleanWALFile();
    }
  }
}

/**
 * @brief Clean up obsolete WAL files
 *
 * Scans the directory containing WAL files and removes those that only contain
 * transactions with IDs less than or equal to the checkpoint transaction ID.
 * This method implements the cleanup logic to prevent unlimited growth of
 * log files while maintaining recovery capability for uncommitted transactions.
 *
 * The cleanup process:
 * 1. Scans the WAL directory for log files
 * 2. Parses each file to extract transaction IDs
 * 3. Determines if all transactions in a file are checkpointed
 * 4. Removes files that contain only checkpointed transactions
 * 5. Preserves files with uncommitted transactions
 */
void WAL::cleanWALFile() {
  // 遍历log_file_所在的文件夹
  std::string dir_path;

  std::unique_lock<std::mutex> lock(mutex_);  // 只在获取当前文件路径时获取锁
  if (active_log_path_.find("/") != std::string::npos) {
    dir_path = active_log_path_.substr(0, active_log_path_.find_last_of("/")) + "/";
  } else {
    dir_path = "./";
  }
  lock.unlock();

  // wal文件格式为:
  // wal.seq

  std::vector<std::pair<size_t, std::string>> wal_paths;

  for (const auto& entry : std::filesystem::directory_iterator(dir_path)) {
    if (entry.is_regular_file() && entry.path().filename().string().substr(0, 4) == "wal.") {
      std::string filename = entry.path().filename().string();
      size_t dot_pos = filename.find_last_of(".");
      std::string seq_str = filename.substr(dot_pos + 1);
      uint64_t seq = std::stoull(seq_str);
      wal_paths.push_back({seq, entry.path().string()});
    }
  }

  // 按照seq升序排序
  std::sort(wal_paths.begin(), wal_paths.end(),
            [](const std::pair<size_t, std::string>& a, const std::pair<size_t, std::string>& b) {
              return a.first < b.first;
            });

  // 判断是否可以删除
  std::vector<FileObj> del_paths;
  for (int idx = 0; idx < wal_paths.size() - 1; idx++) {
    auto cur_path = wal_paths[idx].second;
    auto cur_file = FileObj::open(cur_path, false);
    // 遍历文件记录, 读取所有的tranc_id,
    // 判断是否都小于等于checkpoint_tranc_id_
    size_t offset = 0;
    bool has_unfinished = false;
    while (offset + sizeof(uint16_t) < cur_file.size()) {
      uint16_t record_size = cur_file.read_uint16(offset);
      uint64_t tranc_id = cur_file.read_uint64(offset + sizeof(uint16_t));
      if (tranc_id > checkpoint_tranc_id_) {
        has_unfinished = true;
        break;
      }
    }
    if (!has_unfinished) {
      del_paths.push_back(std::move(cur_file));
    }
  }

  for (auto& del_file : del_paths) {
    del_file.del_file();
  }
}

/**
 * @brief Reset to a new log file when size limit is reached
 *
 * Implements log rotation by creating a new log file when the current file
 * reaches its size limit. The new file uses an incremented sequence number
 * in its filename (e.g., wal.0 -> wal.1). This prevents individual log files
 * from growing too large and helps manage disk space usage.
 *
 * The rotation process:
 * 1. Extracts the sequence number from the current filename
 * 2. Increments the sequence number
 * 3. Creates a new file with the updated sequence number
 * 4. Updates the active file reference for future writes
 */
void WAL::reset_file() {
  // wal文件格式为:
  // wal.seq
  // 当当前wal文件容量超出阈值后, 创建新的文件, 将seq自增

  auto old_path = active_log_path_;
  // 字符串处理获取seq
  auto seq = std::stoi(old_path.substr(old_path.find_last_of(".") + 1));
  seq++;

  active_log_path_ = old_path.substr(0, old_path.find_last_of(".")) + "." + std::to_string(seq);

  // 创建新的文件
  // ? 如果不注释下面这行, debug 模式下 test_wal 能通过但 release 模式下报错
  // log_file_.~FileObj();
  log_file_ = FileObj::create_and_write(active_log_path_, {});
}

}  // namespace tiny_lsm