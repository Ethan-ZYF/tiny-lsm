#pragma once

#include <string>
#include <vector>

// Note: The toml++ library header (e.g., <toml.hpp>) would typically be included here.
// This example proceeds assuming it is included by the corresponding .cpp file.

/**
 * @file toml_config.h
 * @brief Defines the configuration manager for TinyLSM, loaded from a TOML file.
 *
 * This file contains the TomlConfig class, which implements a Singleton pattern
 * to provide global, read-only access to configuration parameters defined in a
 * TOML file.
 */
namespace tiny_lsm {

/**
 * @class TomlConfig
 * @brief A Singleton class to load and manage configuration from a TOML file.
 *
 * This class is responsible for parsing a `config.toml` file upon first access
 * and storing the parameters for various parts of the TinyLSM engine, including
 * core LSM-tree settings, cache capacities, Redis-compatible data structure
 * formatting, and Bloom filter parameters. If the file cannot be read or a
 * parameter is missing, it falls back to sensible default values.
 */
class TomlConfig {
 private:
  std::string config_file_path_;  ///< Stores the path to the loaded configuration file.

  // --- LSM Core ---
  long long lsm_tol_mem_size_limit_;  ///< Total memory size limit for all MemTables combined (in bytes).
  long long lsm_per_mem_size_limit_;  ///< Memory size limit for a single MemTable (in bytes).
  int lsm_block_size_;                ///< Target size for each data block in an SSTable (in bytes).
  int lsm_sst_level_ratio_;           ///< The size ratio between adjacent levels in the LSM-tree (e.g., 10).

  // --- LSM Cache ---
  int lsm_block_cache_capacity_;  ///< The number of blocks the block cache can hold.
  int lsm_block_cache_k_;         ///< The 'k' parameter for the k-LRU cache eviction policy.

  // --- Redis Headers/Separators ---
  std::string redis_expire_header_;       ///< Prefix for keys storing expiration metadata.
  std::string redis_hash_value_preffix_;  ///< Prefix for keys representing hash fields.
  std::string redis_field_prefix_;        ///< Internal prefix for hash field keys.
  char redis_field_separator_;            ///< Separator character used within composite keys for hash fields.
  char redis_list_separator_;             ///< Separator character used within composite keys for list elements.
  std::string redis_sorted_set_prefix_;   ///< Prefix for keys representing sorted set members.
  int redis_sorted_set_score_len_;        ///< The fixed length of the encoded score in sorted set keys.
  std::string redis_set_prefix_;          ///< Prefix for keys representing set members.

  // --- Bloom Filter ---
  int bloom_filter_expected_size_;           ///< Expected number of items to be inserted into a Bloom filter.
  double bloom_filter_expected_error_rate_;  ///< Desired false positive probability for the Bloom filter.

  /**
   * @brief Sets the default values for all configuration parameters.
   *
   * This method is called as a fallback if the configuration file is not found
   * or if specific parameters are missing from the file.
   */
  void setDefaultValues();

  /**
   * @brief Private constructor to enforce the Singleton pattern.
   * @param filePath The path to the TOML configuration file.
   */
  TomlConfig(const std::string& filePath);

  /**
   * @brief Loads and parses the configuration from a TOML file.
   *
   * This method attempts to open and parse the specified TOML file. If successful,
   * it populates the class members. If it fails (e.g., file not found, parse error),
   * it logs an error and relies on the default values.
   *
   * @param filePath The path to the TOML configuration file.
   * @return True on successful load, false on failure.
   */
  bool loadFromFile(const std::string& filePath);

  /**
   * @brief Saves the current configuration back to a TOML file.
   * @param filePath The path where the configuration file will be saved.
   * @return True on successful save, false on failure.
   */
  bool saveToFile(const std::string& filePath);

 public:
  /**
   * @brief Destructor.
   */
  ~TomlConfig();

  // --- Getter Methods ---

  /** @brief Gets the total memory size limit for all MemTables. @return The size limit in bytes. */
  long long getLsmTolMemSizeLimit() const;
  /** @brief Gets the memory size limit for a single MemTable. @return The size limit in bytes. */
  long long getLsmPerMemSizeLimit() const;
  /** @brief Gets the target size for SSTable data blocks. @return The block size in bytes. */
  int getLsmBlockSize() const;
  /** @brief Gets the size ratio between adjacent LSM-tree levels. @return The level ratio. */
  int getLsmSstLevelRatio() const;

  /** @brief Gets the capacity of the block cache. @return The capacity in number of blocks. */
  int getLsmBlockCacheCapacity() const;
  /** @brief Gets the 'k' parameter for the k-LRU cache policy. @return The 'k' value. */
  int getLsmBlockCacheK() const;

  /** @brief Gets the prefix for expiration metadata keys. @return The expiration header string. */
  const std::string& getRedisExpireHeader() const;
  /** @brief Gets the prefix for Redis hash value keys. @return The hash value prefix string. */
  const std::string& getRedisHashValuePreffix() const;
  /** @brief Gets the internal prefix for Redis hash field keys. @return The field prefix string. */
  const std::string& getRedisFieldPrefix() const;
  /** @brief Gets the separator for Redis hash fields. @return The field separator character. */
  char getRedisFieldSeparator() const;
  /** @brief Gets the separator for Redis list elements. @return The list separator character. */
  char getRedisListSeparator() const;
  /** @brief Gets the prefix for Redis sorted set keys. @return The sorted set prefix string. */
  const std::string& getRedisSortedSetPrefix() const;
  /** @brief Gets the fixed length of the encoded score in sorted set keys. @return The score length. */
  int getRedisSortedSetScoreLen() const;
  /** @brief Gets the prefix for Redis set member keys. @return The set prefix string. */
  const std::string& getRedisSetPrefix() const;

  /** @brief Gets the expected number of items for the Bloom filter. @return The expected size. */
  int getBloomFilterExpectedSize() const;
  /** @brief Gets the desired error rate for the Bloom filter. @return The false positive probability. */
  double getBloomFilterExpectedErrorRate() const;

  /**
   * @brief Gets the singleton instance of the TomlConfig.
   * @details This is the public access point for the configuration. On the first call,
   * it loads the configuration from the specified file path. Subsequent calls will
   * return the existing instance without reloading.
   * @param config_path The path to the configuration file (e.g., "config.toml").
   *                    This is only used on the first call to `getInstance`.
   * @return A const reference to the singleton TomlConfig instance.
   */
  static const TomlConfig& getInstance(const std::string& config_path = "config.toml");
};
}  // namespace tiny_lsm