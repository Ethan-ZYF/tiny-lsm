/**
 * @file block_cache.h
 * @brief Defines a block cache manager for SSTable blocks using an LRU-K replacement policy.
 *
 * This file contains the declaration of the BlockCache class, which is responsible
 * for caching data blocks from SSTables to speed up read operations. It uses the
 * LRU-K algorithm to decide which blocks to keep in memory.
 */
#pragma once

#include <sys/types.h>
#include <cstdint>
#include <list>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <utility>
#include <vector>
#include "block.h"

namespace tiny_lsm {

/**
 * @struct CacheItem
 * @brief Represents a single cached block within the BlockCache.
 *
 * This structure holds the necessary information for a cached block, including its
 * identifiers, a pointer to the block data, and metadata for the LRU-K algorithm.
 */
struct CacheItem {
  int sst_id;                          ///< The identifier of the SSTable this block belongs to.
  int block_id;                        ///< The identifier of the block within the SSTable.
  std::shared_ptr<Block> cache_block;  ///< A shared pointer to the actual block data.
  uint64_t access_count;               ///< The number of times this block has been accessed. Used for LRU-K logic.
};

/**
 * @struct pair_hash
 * @brief A custom hash function for std::pair.
 *
 * This functor allows `std::pair<int, int>` to be used as a key in
 * `std::unordered_map`. It combines the hashes of the two elements in the pair.
 */
struct pair_hash {
  template <class T1, class T2>
  std::size_t operator()(const std::pair<T1, T2>& p) const {
    auto hash1 = std::hash<T1>{}(p.first);
    auto hash2 = std::hash<T2>{}(p.second);
    // A simple way to combine two hashes.
    return hash1 ^ (hash2 << 1);
  }
};

/**
 * @struct pair_equal
 * @brief A custom equality comparison function for std::pair.
 *
 * This functor provides the equality comparison logic required for `std::pair` keys
 * in `std::unordered_map`.
 */
struct pair_equal {
  template <class T1, class T2>
  bool operator()(const std::pair<T1, T2>& lhs, const std::pair<T1, T2>& rhs) const {
    return lhs.first == rhs.first && lhs.second == rhs.second;
  }
};

/**
 * @class BlockCache
 * @brief Implements a cache for SSTable blocks using the LRU-K replacement algorithm.
 *
 * The BlockCache stores frequently accessed data blocks in memory to reduce disk I/O.
 * It uses two lists to manage cached items: one for items accessed less than K times
 * (a probationary list) and one for items accessed K or more times (the main cache list).
 * This approach helps prevent popular-for-a-moment items from flushing out genuinely
 * frequently used items. The class is thread-safe.
 */
class BlockCache {
 public:
  /**
   * @brief Constructs a BlockCache with a specified capacity and K value.
   * @param capacity The maximum number of blocks the cache can hold.
   * @param k The access count threshold for promoting a block to the main cache list in the LRU-K algorithm.
   */
  BlockCache(size_t capacity, size_t k);

  /**
   * @brief Destructor for the BlockCache.
   */
  ~BlockCache();

  /**
   * @brief Retrieves a block from the cache.
   *
   * If the block is found in the cache (a "hit"), its access count is updated,
   * and it may be moved according to the LRU-K policy. If not found (a "miss"),
   * a nullptr is returned. This operation is thread-safe.
   *
   * @param sst_id The ID of the SSTable.
   * @param block_id The ID of the block within the SSTable.
   * @return A std::shared_ptr<Block> to the cached block, or nullptr if not found.
   */
  std::shared_ptr<Block> get(int sst_id, int block_id);

  /**
   * @brief Inserts or updates a block in the cache.
   *
   * If the block is already present, it is updated. If not, it is added.
   * If the cache is full, an existing block will be evicted based on the LRU-K policy.
   * New blocks are added to the probationary list (items accessed < K times).
   * This operation is thread-safe.
   *
   * @param sst_id The ID of the SSTable.
   * @param block_id The ID of the block to insert.
   * @param data A std::shared_ptr<Block> to the block data to be cached.
   */
  void put(int sst_id, int block_id, std::shared_ptr<Block> data);

  /**
   * @brief Calculates the current hit rate of the cache.
   *
   * The hit rate is the ratio of successful `get` calls (hits) to the total number
   * of `get` calls (hits + misses).
   *
   * @return The cache hit rate as a double between 0.0 and 1.0.
   */
  double hit_rate() const;

 private:
  size_t capacity_;           ///< The maximum number of items the cache can store.
  size_t k_;                  ///< The access count threshold for the LRU-K algorithm.
  mutable std::mutex mutex_;  ///< A mutex to ensure thread-safe access to cache structures.

  /**
   * @brief A list for items that have been accessed K or more times.
   *
   * This list is managed using a standard LRU policy. The most recently used item is at the front,
   * and the least recently used is at the back.
   */
  std::list<CacheItem> cache_list_greater_k;

  /**
   * @brief A list for items that have been accessed fewer than K times.
   *
   * This acts as a probationary list. Items are evicted from this list first.
   * Once an item's access count reaches K, it is promoted to `cache_list_greater_k`.
   */
  std::list<CacheItem> cache_list_less_k;

  /**
   * @brief A hash map for O(1) average time lookup of cache items.
   *
   * The map's key is a pair of (sst_id, block_id). The value is an iterator
   * pointing to the CacheItem's location in one of the two lists.
   */
  std::unordered_map<std::pair<int, int>, std::list<CacheItem>::iterator, pair_hash, pair_equal> cache_map_;

  /**
   * @brief Updates the access metadata for a cached item.
   *
   * This is called on a cache hit. It increments the item's access count and moves it
   * to the front of its current list. If the access count reaches K, the item is
   * promoted from `cache_list_less_k` to `cache_list_greater_k`.
   *
   * @param it An iterator pointing to the CacheItem to be updated in one of the lists.
   */
  void update_access_count(std::list<CacheItem>::iterator it);

  // Statistics for hit rate calculation
  mutable size_t total_requests_ = 0;  ///< Total number of `get` requests.
  mutable size_t hit_requests_ = 0;    ///< Number of cache hits.
};
}  // namespace tiny_lsm