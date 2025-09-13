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
#include "block/blockmeta.h"
#include "utils/files.h"

namespace tiny_lsm {

// **************************************************
// SST
// **************************************************

std::shared_ptr<SST> SST::open(size_t sst_id, FileObj file, std::shared_ptr<BlockCache> block_cache) {
  // TODO Lab 3.6 打开一个SST文件, 返回一个描述类
  auto sst = std::make_shared<SST>();
  sst->file = std::move(file);
  sst->sst_id = sst_id;
  sst->block_cache = block_cache;
  // 1. 读取文件尾部的 Extra Section
  if (sst->file.size() < sizeof(uint32_t) * 2 + sizeof(uint64_t) * 2) {
    throw std::runtime_error("SST file too small to contain Extra Section");
  }

  size_t extra_offset = sst->file.size() - (sizeof(uint32_t) * 2 + sizeof(uint64_t) * 2);
  auto extra_data = sst->file.read_to_slice(extra_offset, sizeof(uint32_t) * 2 + sizeof(uint64_t) * 2);
  if (extra_data.size() != sizeof(uint32_t) * 2 + sizeof(uint64_t) * 2) {
    throw std::runtime_error("Failed to read Extra Section from SST file");
  }
  memcpy(&sst->meta_block_offset, extra_data.data(), sizeof(uint32_t));
  memcpy(&sst->bloom_offset, extra_data.data() + sizeof(uint32_t), sizeof(uint32_t));
  memcpy(&sst->min_tranc_id_, extra_data.data() + sizeof(uint32_t) * 2, sizeof(uint64_t));
  memcpy(&sst->max_tranc_id_, extra_data.data() + sizeof(uint32_t) * 2 + sizeof(uint64_t), sizeof(uint64_t));
  // 2. 读取并解析 Meta Section
  if (sst->meta_block_offset + sizeof(uint32_t) > sst->file.size()) {
    throw std::runtime_error("Meta block offset out of range");
  }
  uint32_t meta_block_size =
      static_cast<uint32_t>(sst->file.size() - sst->meta_block_offset - sizeof(uint32_t) * 2 - sizeof(uint64_t) * 2);
  auto meta_block_data = sst->file.read_to_slice(sst->meta_block_offset, meta_block_size);
  if (meta_block_data.size() != meta_block_size) {
    throw std::runtime_error("Failed to read Meta Section from SST file");
  }
  sst->meta_entries = BlockMeta::decode_meta_from_slice(meta_block_data);
  if (sst->meta_entries.empty()) {
    throw std::runtime_error("No metadata entries found in SST file");
  }
  sst->first_key = sst->meta_entries.front().first_key;
  sst->last_key = sst->meta_entries.back().last_key;
  // 3. 读取并解析布隆过滤器
  if (sst->bloom_offset != 0) {
    if (sst->bloom_offset + sizeof(uint32_t) > sst->file.size()) {
      throw std::runtime_error("Bloom filter offset out of range");
    }
    uint32_t bloom_size =
        static_cast<uint32_t>(sst->file.size() - sst->bloom_offset - sizeof(uint32_t) * 2 - sizeof(uint64_t) * 2);
    auto bloom_data = sst->file.read_to_slice(sst->bloom_offset, bloom_size);
    if (bloom_data.size() != bloom_size) {
      throw std::runtime_error("Failed to read Bloom filter from SST file");
    }
    auto bloom = BloomFilter::decode(bloom_data);
    sst->bloom_filter = std::make_shared<BloomFilter>(std::move(bloom));
  } else {
    sst->bloom_filter = nullptr;
  }
  return sst;
}

void SST::del_sst() {
  file.del_file();
}

std::shared_ptr<SST> SST::create_sst_with_meta_only(size_t sst_id, size_t file_size, const std::string& first_key,
                                                    const std::string& last_key,
                                                    std::shared_ptr<BlockCache> block_cache) {
  auto sst = std::make_shared<SST>();
  sst->file.set_size(file_size);
  sst->sst_id = sst_id;
  sst->first_key = first_key;
  sst->last_key = last_key;
  sst->meta_block_offset = 0;
  sst->block_cache = block_cache;

  return sst;
}

std::shared_ptr<Block> SST::read_block(size_t block_idx) {
  // TODO: Lab 3.6 根据 block 的 id 读取一个 `Block`
  if (block_idx >= meta_entries.size()) {
    throw std::out_of_range("Block index out of range");
  }
  size_t offset = meta_entries[block_idx].offset;
  size_t next_offset = (block_idx + 1 < meta_entries.size()) ? meta_entries[block_idx + 1].offset : meta_block_offset;
  if (next_offset > file.size() || next_offset < offset) {
    throw std::runtime_error("Invalid block offsets in SST file");
  }
  size_t block_size = next_offset - offset;
  auto block_data = file.read_to_slice(offset, block_size);
  if (block_data.size() != block_size) {
    throw std::runtime_error("Failed to read block data from SST file");
  }
  auto block = Block::decode(block_data, false);
  if (block != nullptr) {
    return block;
  }
  return nullptr;
}

size_t SST::find_block_idx(const std::string& key) {
  // 先在布隆过滤器判断key是否存在
  // TODO: Lab 3.6 二分查找
  // ? 给定一个 `key`, 返回其所属的 `block` 的索引
  // ? 如果没有找到包含该 `key` 的 Block，返回-1
  if (bloom_filter != nullptr && !bloom_filter->possibly_contains(key)) {
    return -1;  // 布隆过滤器判断key不存在
  }
  size_t left = 0;
  size_t right = meta_entries.size();
  while (left < right) {
    size_t mid = left + (right - left) / 2;
    if (meta_entries[mid].first_key <= key && key <= meta_entries[mid].last_key) {
      return mid;  // 找到包含key的block
    } else if (meta_entries[mid].first_key > key) {
      right = mid;
    } else {
      left = mid + 1;
    }
  }
  return -1;  // 没有找到包含key的block
}

SstIterator SST::get(const std::string& key, uint64_t tranc_id) {
  // TODO: Lab 3.6 根据查询`key`返回一个迭代器
  // ? 如果`key`不存在, 返回一个无效的迭代器即可
  size_t block_idx = find_block_idx(key);
  if (block_idx == (size_t)-1) {
    return end();
  }
  auto block = read_block(block_idx);
  if (block == nullptr) {
    return end();
  }
  auto idx_opt = block->get_idx_binary(key, tranc_id);
  if (!idx_opt.has_value()) {
    return end();
  }
  auto block_it = std::make_shared<BlockIterator>(block, *idx_opt, tranc_id);
  SstIterator it(shared_from_this(), key, tranc_id);
  it.set_block_idx(block_idx);
  it.set_block_it(block_it);
  return it;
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
  // TODO: Lab 3.6 返回起始位置迭代器
  if (meta_entries.empty()) {
    return end();
  }
  auto block = read_block(0);
  if (block == nullptr) {
    return end();
  }
  auto block_it = std::make_shared<BlockIterator>(block, 0, tranc_id);
  SstIterator it(shared_from_this(), first_key, tranc_id);
  it.set_block_idx(0);
  it.set_block_it(block_it);
  return it;
}

SstIterator SST::end() {
  // TODO: Lab 3.6 返回终止位置迭代器
  return SstIterator(nullptr, "", 0);
}

std::pair<uint64_t, uint64_t> SST::get_tranc_id_range() const {
  return std::make_pair(min_tranc_id_, max_tranc_id_);
}

// **************************************************
// SSTBuilder
// **************************************************

SSTBuilder::SSTBuilder(size_t block_size, bool has_bloom) : block(block_size) {
  // 初始化第一个block
  if (has_bloom) {
    bloom_filter = std::make_shared<BloomFilter>(TomlConfig::getInstance().getBloomFilterExpectedSize(),
                                                 TomlConfig::getInstance().getBloomFilterExpectedErrorRate());
  }
  meta_entries.clear();
  data.clear();
  first_key.clear();
  last_key.clear();
}

void SSTBuilder::add(const std::string& key, const std::string& value, uint64_t tranc_id) {
  // TODO: Lab 3.5 添加键值对
  // ? 注意更新 `first_key` 和 `last_key`
  // ? 注意更新 `min_tranc_id_` 和 `max_tranc_id_
  if (first_key.empty()) {
    first_key = key;
  }
  if (bloom_filter) {
    bloom_filter->add(key);
  }
  if (tranc_id < min_tranc_id_) {
    min_tranc_id_ = tranc_id;
  }
  if (tranc_id > max_tranc_id_) {
    max_tranc_id_ = tranc_id;
  }
  bool force_write = false;
  if (key == last_key) {
    force_write = true;
  }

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
  // TODO: Lab 3.5 构建块
  // ? 当 add
  auto old_block = block.encode();
  size_t offset = data.size();
  data.insert(data.end(), old_block.begin(), old_block.end());
  BlockMeta meta;
  meta.offset = offset;
  meta.first_key = block.get_first_key();
  meta.last_key = last_key;
  meta_entries.push_back(meta);
  block = Block(block_size);  // 创建一个新的 block
}

std::shared_ptr<SST> SSTBuilder::build(size_t sst_id, const std::string& path,
                                       std::shared_ptr<BlockCache> block_cache) {
  // TODO 3.5 构建一个SST
  // ? 将剩余的 block 写入 data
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