/**
 * @file sst.cpp
 * @brief SST (Sorted String Table) Implementation
 *
 * This file contains the implementation of SST files, which are immutable,
 * sorted data files used in LSM-Tree storage systems. SST files provide
 * efficient storage and retrieval of key-value pairs with the following features:
 *
 * - Immutable sorted data blocks for fast range queries
 * - Block-based storage with configurable block sizes
 * - Bloom filters for efficient negative lookups
 * - Metadata blocks for indexing and fast key location
 * - Transaction ID ranges for MVCC support
 * - Block caching for improved read performance
 *
 * SST files are organized in levels within the LSM-Tree, with Level 0 allowing
 * overlapping key ranges and higher levels maintaining non-overlapping ranges
 * for efficient compaction strategies.
 */

#include "../../include/sst/sst.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <stdexcept>
#include "../../include/config/config.h"
#include "../../include/consts.h"
#include "../../include/sst/sst_iterator.h"

namespace tiny_lsm {

// **************************************************
// SST
// **************************************************

/**
 * @brief Opens and loads an existing SST file from disk
 *
 * @param sst_id Unique identifier for this SST file
 * @param file File object representing the SST file on disk
 * @param block_cache Shared block cache for caching frequently accessed blocks
 * @return Shared pointer to the loaded SST object
 *
 * This method loads an SST file from disk and reconstructs its in-memory metadata:
 * 1. Reads transaction ID range (min/max) from the end of the file
 * 2. Reads metadata block offset and bloom filter offset
 * 3. Loads bloom filter data if present
 * 4. Decodes metadata blocks containing block boundaries
 * 5. Sets up first and last keys for range queries
 *
 * The SST file format includes:
 * - Data blocks containing sorted key-value pairs
 * - Metadata block with block boundaries and statistics
 * - Optional bloom filter for negative lookup optimization
 * - Footer with offsets and transaction ID range
 */
std::shared_ptr<SST> SST::open(size_t sst_id, FileObj file, std::shared_ptr<BlockCache> block_cache) {
  auto sst = std::make_shared<SST>();
  sst->sst_id = sst_id;
  sst->file = std::move(file);
  sst->block_cache = block_cache;

  size_t file_size = sst->file.size();
  // 读取文件末尾的元数据块
  if (file_size < sizeof(uint64_t) * 2 + sizeof(uint32_t) * 2) {
    throw std::runtime_error("Invalid SST file: too small");
  }

  // 0. 读取最大和最小的事务id
  auto max_tranc_id = sst->file.read_to_slice(file_size - sizeof(uint64_t), sizeof(uint64_t));
  memcpy(&sst->max_tranc_id_, max_tranc_id.data(), sizeof(uint64_t));

  auto min_tranc_id = sst->file.read_to_slice(file_size - sizeof(uint64_t) * 2, sizeof(uint64_t));
  memcpy(&sst->min_tranc_id_, min_tranc_id.data(), sizeof(uint64_t));

  // 1. 读取元数据块的偏移量, 最后8字节: 2个 uint32_t,
  // 分别是 meta 和 bloom 的 offset

  auto bloom_offset_bytes =
      sst->file.read_to_slice(file_size - sizeof(uint64_t) * 2 - sizeof(uint32_t), sizeof(uint32_t));
  memcpy(&sst->bloom_offset, bloom_offset_bytes.data(), sizeof(uint32_t));

  auto meta_offset_bytes =
      sst->file.read_to_slice(file_size - sizeof(uint64_t) * 2 - sizeof(uint32_t) * 2, sizeof(uint32_t));
  memcpy(&sst->meta_block_offset, meta_offset_bytes.data(), sizeof(uint32_t));

  // 2. 读取 bloom filter
  if (sst->bloom_offset + 2 * sizeof(uint32_t) + 2 * sizeof(uint64_t) < file_size) {
    // 布隆过滤器偏移量 + 2*uint32_t 的大小小于文件大小
    // 表示存在布隆过滤器
    uint32_t bloom_size = file_size - sizeof(uint64_t) * 2 - sst->bloom_offset - sizeof(uint32_t) * 2;
    auto bloom_bytes = sst->file.read_to_slice(sst->bloom_offset, bloom_size);

    auto bloom = BloomFilter::decode(bloom_bytes);
    sst->bloom_filter = std::make_shared<BloomFilter>(std::move(bloom));
  }

  // 3. 读取并解码元数据块
  uint32_t meta_size = sst->bloom_offset - sst->meta_block_offset;
  auto meta_bytes = sst->file.read_to_slice(sst->meta_block_offset, meta_size);
  sst->meta_entries = BlockMeta::decode_meta_from_slice(meta_bytes);

  // 4. 设置首尾key
  if (!sst->meta_entries.empty()) {
    sst->first_key = sst->meta_entries.front().first_key;
    sst->last_key = sst->meta_entries.back().last_key;
  }

  return sst;
}

void SST::del_sst() {
  file.del_file();
}

std::shared_ptr<Block> SST::read_block(size_t block_idx) {
  if (block_idx >= meta_entries.size()) {
    throw std::out_of_range("Block index out of range");
  }

  // 先从缓存中查找
  if (block_cache != nullptr) {
    auto cache_ptr = block_cache->get(this->sst_id, block_idx);
    if (cache_ptr != nullptr) {
      return cache_ptr;
    }
  } else {
    throw std::runtime_error("Block cache not set");
  }

  const auto& meta = meta_entries[block_idx];
  size_t block_size;

  // 计算block大小
  if (block_idx == meta_entries.size() - 1) {
    block_size = meta_block_offset - meta.offset;
  } else {
    block_size = meta_entries[block_idx + 1].offset - meta.offset;
  }

  // 读取block数据
  auto block_data = file.read_to_slice(meta.offset, block_size);
  auto block_res = Block::decode(block_data, true);

  // 更新缓存
  if (block_cache != nullptr) {
    block_cache->put(this->sst_id, block_idx, block_res);
  } else {
    throw std::runtime_error("Block cache not set");
  }
  return block_res;
}

/**
 * @brief Finds the block index that may contain the given key
 *
 * @param key The key to search for
 * @return Block index if found, -1 if key is definitely not in this SST
 *
 * This method uses a two-step approach to locate the correct block:
 * 1. First checks the bloom filter (if available) for quick negative lookup
 * 2. Then performs binary search on metadata entries to find the block
 *
 * The binary search compares the target key against the first and last
 * keys of each block to determine which block might contain it.
 * This enables efficient key lookup without loading all blocks into memory.
 */
size_t SST::find_block_idx(const std::string& key) {
  // 先在布隆过滤器判断key是否存在
  if (bloom_filter != nullptr && !bloom_filter->possibly_contains(key)) {
    return -1;
  }

  // 二分查找
  size_t left = 0;
  size_t right = meta_entries.size();

  while (left < right) {
    size_t mid = (left + right) / 2;
    const auto& meta = meta_entries[mid];

    if (key < meta.first_key) {
      right = mid;
    } else if (key > meta.last_key) {
      left = mid + 1;
    } else {
      return mid;
    }
  }

  if (left >= meta_entries.size()) {
    // 如果没有找到完全匹配的块，返回-1
    return -1;
  }
  return left;
}

SstIterator SST::get(const std::string& key, uint64_t tranc_id) {
  if (key < first_key || key > last_key) {
    return this->end();
  }

  // 在布隆过滤器判断key是否存在
  if (bloom_filter != nullptr && !bloom_filter->possibly_contains(key)) {
    return this->end();
  }

  return SstIterator(shared_from_this(), key, tranc_id);
}

size_t SST::num_blocks() const {
  return meta_entries.size();
}

std::string SST::get_first_key() const {
  return first_key;
}

std::string SST::get_last_key() const {
  return last_key;
}

size_t SST::sst_size() const {
  return file.size();
}

size_t SST::get_sst_id() const {
  return sst_id;
}

SstIterator SST::begin(uint64_t tranc_id) {
  return SstIterator(shared_from_this(), tranc_id);
}

SstIterator SST::end() {
  SstIterator res(shared_from_this(), 0);
  res.m_block_idx = meta_entries.size();
  res.m_block_it = nullptr;
  return res;
}

std::pair<uint64_t, uint64_t> SST::get_tranc_id_range() const {
  return std::make_pair(min_tranc_id_, max_tranc_id_);
}

// **************************************************
// SSTBuilder
// **************************************************

/**
 * @brief Constructs a new SSTBuilder instance
 *
 * @param block_size Size of each data block in bytes
 * @param has_bloom Whether to include a bloom filter in the SST
 *
 * Initializes the builder with:
 * - An empty data block of specified size
 * - Optional bloom filter for negative lookup optimization
 * - Empty metadata and data containers
 * - Cleared first/last key tracking
 */
SSTBuilder::SSTBuilder(size_t block_size, bool has_bloom) : block(block_size) {
  // Initialize first block
  if (has_bloom) {
    bloom_filter = std::make_shared<BloomFilter>(TomlConfig::getInstance().getBloomFilterExpectedSize(),
                                                 TomlConfig::getInstance().getBloomFilterExpectedErrorRate());
  }
  meta_entries.clear();
  data.clear();
  first_key.clear();
  last_key.clear();
}

/**
 * @brief Adds a key-value pair to the SST being built
 *
 * @param key The key to add
 * @param value The value to associate with the key
 * @param tranc_id Transaction ID for MVCC support
 *
 * This method handles the addition of key-value pairs to the SST:
 * 1. Records the first key for metadata purposes
 * 2. Adds the key to the bloom filter (if enabled)
 * 3. Updates the transaction ID range tracking
 * 4. Attempts to add the entry to the current block
 * 5. Creates a new block if the current block is full
 *
 * Special handling is provided for duplicate keys to ensure they are
 * stored in the same block, which is important for correct range query
 * behavior.
 */
void SSTBuilder::add(const std::string& key, const std::string& value, uint64_t tranc_id) {
  // 记录第一个key
  if (first_key.empty()) {
    first_key = key;
  }

  // 在 布隆过滤器 中添加key
  if (bloom_filter != nullptr) {
    bloom_filter->add(key);
  }

  // 记录 事务id 范围
  max_tranc_id_ = std::max(max_tranc_id_, tranc_id);
  min_tranc_id_ = std::min(min_tranc_id_, tranc_id);

  bool force_write = key == last_key;
  // 连续出现相同的 key 必须位于 同一个 block 中

  if (block.add_entry(key, value, tranc_id, force_write)) {
    // block 满足容量限制, 插入成功
    last_key = key;
    return;
  }

  finish_block();  // 将当前 block 写入

  block.add_entry(key, value, tranc_id, false);
  first_key = key;
  last_key = key;  // 更新最后一个key
}

size_t SSTBuilder::estimated_size() const {
  return data.size();
}

void SSTBuilder::finish_block() {
  auto old_block = std::move(this->block);
  auto encoded_block = old_block.encode();

  meta_entries.emplace_back(data.size(), first_key, last_key);

  // 预分配空间并添加数据
  data.reserve(data.size() + encoded_block.size());
  data.insert(data.end(), encoded_block.begin(), encoded_block.end());
}

std::shared_ptr<SST> SSTBuilder::build(size_t sst_id, const std::string& path,
                                       std::shared_ptr<BlockCache> block_cache) {
  // 完成最后一个block
  if (!block.is_empty()) {
    finish_block();
  }

  // 如果没有数据，抛出异常
  if (meta_entries.empty()) {
    throw std::runtime_error("Cannot build empty SST");
  }

  // 编码元数据块
  std::vector<uint8_t> meta_block;
  BlockMeta::encode_meta_to_slice(meta_entries, meta_block);

  // 计算元数据块的偏移量
  uint32_t meta_offset = data.size();

  // 构建完整的文件内容
  // 1. 已有的数据块
  std::vector<uint8_t> file_content = std::move(data);

  // 2. 添加元数据块
  file_content.insert(file_content.end(), meta_block.begin(), meta_block.end());

  // 3. 编码布隆过滤器
  uint32_t bloom_offset = file_content.size();
  if (bloom_filter != nullptr) {
    auto bf_data = bloom_filter->encode();
    file_content.insert(file_content.end(), bf_data.begin(), bf_data.end());
  }

  auto extra_len = sizeof(uint32_t) * 2 + sizeof(uint64_t) * 2;
  file_content.resize(file_content.size() + extra_len);
  // sizeof(uint32_t) * 2  表示: 元数据块的偏移量, 布隆过滤器偏移量,
  // sizeof(uint64_t) * 2  表示: 最小事务id,, 最大事务id

  // 4. 添加元数据块偏移量
  memcpy(file_content.data() + file_content.size() - extra_len, &meta_offset, sizeof(uint32_t));

  // 5. 添加布隆过滤器偏移量
  memcpy(file_content.data() + file_content.size() - extra_len + sizeof(uint32_t), &bloom_offset, sizeof(uint32_t));

  // 6. 添加最大和最小的事务id
  memcpy(file_content.data() + file_content.size() - sizeof(uint64_t) * 2, &min_tranc_id_, sizeof(uint64_t));
  memcpy(file_content.data() + file_content.size() - sizeof(uint64_t), &max_tranc_id_, sizeof(uint64_t));

  // 创建文件
  FileObj file = FileObj::create_and_write(path, file_content);

  // 返回SST对象
  auto res = std::make_shared<SST>();

  res->sst_id = sst_id;
  res->file = std::move(file);
  res->first_key = meta_entries.front().first_key;
  res->last_key = meta_entries.back().last_key;
  res->meta_block_offset = meta_offset;
  res->bloom_filter = this->bloom_filter;
  res->bloom_offset = bloom_offset;
  res->meta_entries = std::move(meta_entries);
  res->block_cache = block_cache;
  res->max_tranc_id_ = max_tranc_id_;
  res->min_tranc_id_ = min_tranc_id_;

  return res;
}
}  // namespace tiny_lsm