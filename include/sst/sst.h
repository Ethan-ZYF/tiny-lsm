#pragma once

/**
 * @file sst.h
 * @brief SSTable (Sorted String Table) implementation for LSM-Tree
 * @details Implements immutable sorted string tables with block-based storage,
 *          metadata, and bloom filter support
 *
 * SST File Structure (based on https://skyzh.github.io/mini-lsm/week1-04-sst.html):
 * ------------------------------------------------------------------------
 * |         Block Section         |  Meta Section | Extra                |
 * ------------------------------------------------------------------------
 * | data block | ... | data block |    metadata   | metadata offset (32) |
 * ------------------------------------------------------------------------
 *
 * MetaEntry Structure:
 * ---------------------------------------------------------------------------------------------------
 * | offset(32) | 1st_key_len(16) | 1st_key(1st_key_len) | last_key_len(16) |
 * last_key(last_key_len) |
 * ---------------------------------------------------------------------------------------------------
 *
 * Meta Section Structure:
 * ---------------------------------------------------------------
 * | num_entries (32) | MetaEntry | ... | MetaEntry | Hash (32) |
 * ---------------------------------------------------------------
 * num_entries: length of metadata array
 * Hash: hash value of metadata array (excluding num_entries), for integrity verification
 */

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "../block/block.h"
#include "../block/block_cache.h"
#include "../block/blockmeta.h"
#include "../utils/bloom_filter.h"
#include "../utils/files.h"

namespace tiny_lsm {

class SstIterator;

/**
 * @class SST
 * @brief Sorted String Table (SSTable) implementation
 * @details Immutable sorted data file containing blocks of key-value pairs
 *          with metadata and bloom filter for efficient lookups
 */

class SST : public std::enable_shared_from_this<SST> {
  friend class SSTBuilder;
  friend std::optional<std::pair<SstIterator, SstIterator>> sst_iters_monotony_predicate(
      std::shared_ptr<SST> sst, uint64_t tranc_id, std::function<int(const std::string&)> predicate);

 private:
  FileObj file;                           ///< File object for SST storage
  std::vector<BlockMeta> meta_entries;    ///< Block metadata entries
  uint32_t bloom_offset;                  ///< Offset to bloom filter data
  uint32_t meta_block_offset;             ///< Offset to metadata section
  size_t sst_id;                          ///< Unique SST identifier
  std::string first_key;                  ///< First key in the SST
  std::string last_key;                   ///< Last key in the SST
  std::shared_ptr<BloomFilter> bloom_filter;  ///< Bloom filter for key existence checking
  std::shared_ptr<BlockCache> block_cache;    ///< Block cache for performance
  uint64_t min_tranc_id_ = UINT64_MAX;    ///< Minimum transaction ID in SST
  uint64_t max_tranc_id_ = 0;             ///< Maximum transaction ID in SST

 public:
  /**
   * @brief Open SST from file
   * @param sst_id Unique SST identifier
   * @param file File object
   * @param block_cache Block cache for performance
   * @return Shared pointer to opened SST
   */
  static std::shared_ptr<SST> open(size_t sst_id, FileObj file, std::shared_ptr<BlockCache> block_cache);

  /**
   * @brief Delete SST file
   */
  void del_sst();

  /**
   * @brief Read block by index
   * @param block_idx Block index
   * @return Shared pointer to Block object
   */
  std::shared_ptr<Block> read_block(size_t block_idx);

  /**
   * @brief Find block index containing the key
   * @param key Key to search for
   * @return Block index containing the key
   */
  size_t find_block_idx(const std::string& key);

  /**
   * @brief Get iterator for key lookup
   * @param key Key to search for
   * @param tranc_id Transaction ID for visibility
   * @return Iterator pointing to key or end iterator
   */
  SstIterator get(const std::string& key, uint64_t tranc_id);

  /**
   * @brief Get number of blocks in SST
   * @return Block count
   */
  size_t num_blocks() const;

  /**
   * @brief Get first key in SST
   * @return First key string
   */
  std::string get_first_key() const;

  /**
   * @brief Get last key in SST
   * @return Last key string
   */
  std::string get_last_key() const;

  /**
   * @brief Get SST size
   * @return Size in bytes
   */
  size_t sst_size() const;

  /**
   * @brief Get SST ID
   * @return SST identifier
   */
  size_t get_sst_id() const;

  /**
   * @brief Get iterators based on predicate function
   * @param predicate Function to filter elements
   * @return Optional pair of iterators (begin, end)
   */
  std::optional<std::pair<SstIterator, SstIterator>> iters_monotony_predicate(
      std::function<bool(const std::string&)> predicate);

  /**
   * @brief Get begin iterator
   * @param tranc_id Transaction ID for visibility
   * @return Iterator pointing to first element
   */
  SstIterator begin(uint64_t tranc_id);

  /**
   * @brief Get end iterator
   * @return Iterator pointing past the last element
   */
  SstIterator end();

  /**
   * @brief Get transaction ID range in SST
   * @return Pair of (min_tranc_id, max_tranc_id)
   */
  std::pair<uint64_t, uint64_t> get_tranc_id_range() const;
};

/**
 * @class SSTBuilder
 * @brief Builder class for creating SST files
 * @details Provides incremental construction of SST files with block-based storage
 */
class SSTBuilder {
 private:
  Block block;                          ///< Current block being built
  std::string first_key;                ///< First key in current SST
  std::string last_key;                 ///< Last key in current SST
  std::vector<BlockMeta> meta_entries;  ///< Block metadata entries
  std::vector<uint8_t> data;           ///< Encoded SST data
  size_t block_size;                    ///< Target block size
  std::shared_ptr<BloomFilter> bloom_filter;  ///< Bloom filter for key existence
  uint64_t min_tranc_id_ = UINT64_MAX;  ///< Minimum transaction ID
  uint64_t max_tranc_id_ = 0;           ///< Maximum transaction ID

 public:
  /**
   * @brief Constructor for SSTBuilder
   * @param block_size Target size for each block
   * @param has_bloom Whether to include bloom filter
   */
  SSTBuilder(size_t block_size, bool has_bloom);

  /**
   * @brief Add key-value pair to SST
   * @param key Key to add
   * @param value Value to add
   * @param tranc_id Transaction ID
   */
  void add(const std::string& key, const std::string& value, uint64_t tranc_id);

  /**
   * @brief Estimate final SST size
   * @return Estimated size in bytes
   */
  size_t estimated_size() const;

  /**
   * @brief Finish current block and start new one
   * @details Writes current block to data and creates new block
   */
  void finish_block();

  /**
   * @brief Build SST file and return SST object
   * @param sst_id Unique SST identifier
   * @param path File path for SST storage
   * @param block_cache Block cache for performance
   * @return Shared pointer to built SST object
   */
  std::shared_ptr<SST> build(size_t sst_id, const std::string& path, std::shared_ptr<BlockCache> block_cache);
};
}  // namespace tiny_lsm