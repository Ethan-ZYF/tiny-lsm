/**
 * @file consts.h
 * @brief Constants and configuration parameters for TinyLSM storage engine
 *
 * This file contains all the constant definitions and configuration parameters
 * for the TinyLSM storage engine. Note: Configuration parameters have been
 * migrated to config.toml, this header file is marked as deprecated.
 */

#pragma once

namespace tiny_lsm {

#define LSM_TOL_MEM_SIZE_LIMIT (64 * 1024 * 1024) ///< Total memory table size limit, 64MB
#define LSM_PER_MEM_SIZE_LIMIT (4 * 1024 * 1024)  ///< Per memory table size limit, 4MB
#define LSM_BLOCK_SIZE (32 * 1024)                ///< Block size, 32KB

#define LSM_SST_LEVEL_RATIO 4 ///< Size ratio between different SST levels

/// Small batch data for testing, comment out the above definitions during testing
// #define LSM_TOL_MEM_SIZE_LIMIT (4  * 1024) ///< Memory table size limit, 4KB
// #define LSM_PER_MEM_SIZE_LIMIT (1 * 1024) ///< Memory table size limit, 1KB
// #define LSM_BLOCK_SIZE (256)               ///< Block size, 1KB

#define LSMmm_BLOCK_CACHE_CAPACITY 1024 ///< Block cache capacity for cache pool
#define LSMmm_BLOCK_CACHE_K 8           ///< LRU-K K value for cache pool

/// Redis Headers
#define REDIS_EXPIRE_HEADER "REDIS_EXPIRE_"          ///< Expiration time prefix
#define REDIS_HASH_VALUE_PREFFIX "REDIS_HASH_VALUE_" ///< Hash table value prefix
#define REDIS_FIELD_PREFIX "REDIS_FIELD_"            ///< Hash table field prefix
#define REDIS_FIELD_SEPARATOR '$'                    ///< Hash table field separator
#define REDIS_LIST_SEPARATOR '#'                     ///< List element separator
#define REDIS_SORTED_SET_PREFIX "REDIS_SORTED_SET_"  ///< Sorted set prefix
#define REDIS_SORTED_SET_SCORE_LEN 32                ///< Sorted set score length
#define REDIS_SET_PREFIX "REDIS_SET_"                ///< Unordered set prefix

/// Bloom Filter
#define BLOOM_FILTER_EXPECTED_SIZE 65536
#define BLOOM_FILTER_EXPECTED_ERROR_RATE 0.1
} // namespace tiny_lsm