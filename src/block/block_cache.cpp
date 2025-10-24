#include "../../include/block/block_cache.h"
#include <chrono>
#include <list>
#include <memory>
#include <mutex>
#include <unordered_map>
#include "../../include/block/block.h"

namespace tiny_lsm {
BlockCache::BlockCache(size_t capacity, size_t k) : capacity_(capacity), k_(k) {}

BlockCache::~BlockCache() = default;

std::shared_ptr<Block> BlockCache::get(int sst_id, int block_id) {
  std::lock_guard<std::mutex> lock(mutex_);
  // 先通过cache_map_查询缓存项的迭代器, 通过迭代器的访问次数判断其属于哪个链表。
  // 访问次数 < k -> 属于 cache_list_less_k
  // 如果访问次数 == k-1，更新访问次数后就就等于k了，将其重新置于cache_list_greater_k的头部。
  // 否则更新后仍然属于cache_list_greater_k，但需要将其移动到cache_list_greater_k的头部。
  // 访问次数 = k -> 属于 cache_list_greater_k, 将其置于cache_list_greater_k的头部。但访问次数就固定在k, 不继续增长了
  auto key = std::make_pair(sst_id, block_id);
  total_requests_++;
  auto it = cache_map_.find(key);
  if (it == cache_map_.end()) {
    // 未命中
    return nullptr;
  }
  // 命中
  hit_requests_++;
  update_access_count(it->second);
  return it->second->cache_block;
}

void BlockCache::put(int sst_id, int block_id, std::shared_ptr<Block> block) {
  std::lock_guard<std::mutex> lock(mutex_);
  // 先通过cache_map_查询缓存项是否存在, 存在则按照之前的步骤更新缓存项即可
  // 不存在的话, 判断缓存池是否已满
  // 没有满
  // 直接插入到cache_list_less_k头部，并更新cache_map_索引。
  // 满了
  // 如果cache_list_less_k不为空，从cache_list_less_k末尾淘汰一个缓存项，并插入新的缓存项到cache_list_less_k头部。
  // 如果cache_list_less_k为空，从cache_list_greater_k末尾淘汰一个缓存项，并插入新的缓存项到cache_list_less_k。

  auto key = std::make_pair(sst_id, block_id);
  auto it = cache_map_.find(key);
  if (it != cache_map_.end()) {
    // 已存在，更新访问次数
    update_access_count(it->second);
    it->second->cache_block = block;  // 更新数据
    return;
  }

  // 不存在，插入新缓存项
  if (cache_map_.size() >= capacity_) {
    // 缓存已满，进行淘汰
    if (!cache_list_less_k.empty()) {
      // 从cache_list_less_k淘汰
      auto last_it = --cache_list_less_k.end();
      cache_map_.erase(std::make_pair(last_it->sst_id, last_it->block_id));
      cache_list_less_k.pop_back();
    } else if (!cache_list_greater_k.empty()) {
      // 从cache_list_greater_k淘汰
      auto last_it = --cache_list_greater_k.end();
      cache_map_.erase(std::make_pair(last_it->sst_id, last_it->block_id));
      cache_list_greater_k.pop_back();
    } else {
      return;
    }
  }

  // 插入新缓存项
  auto new_item = CacheItem{sst_id, block_id, block};
  // Insert once at the front and store the iterator in the map
  cache_list_less_k.push_front(new_item);
  cache_map_[std::make_pair(sst_id, block_id)] = cache_list_less_k.begin();
}

double BlockCache::hit_rate() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return total_requests_ == 0 ? 0.0 : static_cast<double>(hit_requests_) / total_requests_;
}

void BlockCache::update_access_count(std::list<CacheItem>::iterator it) {
  // Note: iterator 'it' may belong to either list. We need to branch based on which list
  // the iterator points to. We'll check by trying to find it in less_k first using address
  // comparison is not portable; instead, rely on the fact that callers always pass an
  // iterator that came from the correct list and that map stores iterators to the
  // corresponding list. We'll inspect the access_count to decide movement.

  it->access_count++;
  if (it->access_count < k_) {
    // Still in less_k: move to front of less_k
    cache_list_less_k.splice(cache_list_less_k.begin(), cache_list_less_k, it);
  } else if (it->access_count == k_) {
    // Promote to greater_k: move element from less_k to front of greater_k
    CacheItem item = *it;
    // erase the element from less_k using the iterator
    cache_list_less_k.erase(it);
    item.access_count = k_;
    cache_list_greater_k.push_front(item);
    cache_map_[std::make_pair(item.sst_id, item.block_id)] = cache_list_greater_k.begin();
  } else {
    // access_count > k_ => should be in greater_k: move to front of greater_k
    cache_list_greater_k.splice(cache_list_greater_k.begin(), cache_list_greater_k, it);
  }
}
}  // namespace tiny_lsm