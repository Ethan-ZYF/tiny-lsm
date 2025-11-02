#include "../../include/redis_wrapper/redis_wrapper.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <sstream>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>
#include "../../include/config/config.h"

namespace tiny_lsm {

// Helper functions
RedisWrapper::RedisWrapper(const std::string& db_path) {
  this->lsm = std::make_unique<LSM>(db_path);
}

// --- serialize/deserialize field list for hash metadata ---
std::vector<std::string> get_fields_from_hash_value(const std::optional<std::string>& field_list_opt) {
  if (!field_list_opt.has_value()) {
    return {};
  }
  const std::string& s = field_list_opt.value();
  if (s.empty()) {
    return {};
  }
  char sep = TomlConfig::getInstance().getRedisFieldSeparator();
  std::vector<std::string> fields;
  size_t start = 0;
  while (start <= s.size()) {
    size_t pos = s.find(sep, start);
    if (pos == std::string::npos) {
      fields.emplace_back(s.substr(start));
      break;
    }
    fields.emplace_back(s.substr(start, pos - start));
    start = pos + 1;
  }
  return fields;
}

std::string get_hash_value_from_fields(const std::vector<std::string>& fields) {
  if (fields.empty()) {
    return std::string();
  }
  char sep = TomlConfig::getInstance().getRedisFieldSeparator();
  std::string out;
  out.reserve(fields.size() * 8);
  for (size_t i = 0; i < fields.size(); ++i) {
    out += fields[i];
    if (i + 1 < fields.size())
      out.push_back(sep);
  }
  return out;
}

std::vector<std::string> RedisWrapper::split(const std::string& str, char delimiter) {
  std::vector<std::string> tokens;
  std::istringstream iss(str);
  std::string token;
  while (std::getline(iss, token, delimiter)) {
    if (!token.empty()) {
      tokens.push_back(token);
    }
  }
  return tokens;
}

std::string RedisWrapper::join(const std::vector<std::string>& elements, char delimiter) {
  std::ostringstream oss;
  for (size_t i = 0; i < elements.size(); ++i) {
    if (i > 0) {
      oss << delimiter;
    }
    oss << elements[i];
  }
  return oss.str();
}

// ************************ Redis Helper Func *************************
inline std::string get_hash_field_key(const std::string& key, const std::string& field) {
  return TomlConfig::getInstance().getRedisFieldPrefix() + key + "_" + field;
}

inline bool is_value_hash(const std::string& key) {
  return key.find(TomlConfig::getInstance().getRedisHashValuePreffix()) == 0;
}

inline std::string get_expire_key(const std::string& key) {
  return TomlConfig::getInstance().getRedisExpireHeader() + key;
}

inline std::string get_expire_time(const std::string& expire_duration) {
  auto now = std::chrono::system_clock::now();
  auto expire_time = std::chrono::system_clock::to_time_t(now) + std::stoll(expire_duration);
  return std::to_string(expire_time);
}

inline std::string get_zset_key_prefix(const std::string& key) {
  return TomlConfig::getInstance().getRedisSortedSetPrefix() + key + "_";
}

inline std::string get_zset_score_prefix(const std::string& key) {
  return TomlConfig::getInstance().getRedisSortedSetPrefix() + key + "_SCORE_";
}

inline std::string get_zset_elem_prefix(const std::string& key) {
  return TomlConfig::getInstance().getRedisSortedSetPrefix() + key + "_ELEM_";
}

inline std::string get_zset_score_item(const std::string& key) {
  // 定义 _SCORE_ 的前缀
  const std::string score_prefix = "_SCORE_";

  // 找到 _SCORE_ 的位置
  size_t score_pos = key.find(score_prefix);

  // 如果找到了 _SCORE_，则返回其右边的部分；否则返回空字符串
  if (score_pos != std::string::npos) {
    return key.substr(score_pos + score_prefix.size());
  } else {
    return "";
  }
}

inline std::string get_set_key_prefix(const std::string& key) {
  return TomlConfig::getInstance().getRedisSetPrefix() + key + "_";
}

inline std::string get_set_member_key(const std::string& key, const std::string& elem) {
  return TomlConfig::getInstance().getRedisSetPrefix() + key + "_" + elem;
}

inline std::string get_set_member_value() {
  return "1";
}

inline std::string get_set_member_prefix(const std::string& key) {
  return TomlConfig::getInstance().getRedisSetPrefix() + key + "_";
}

// ************************* Redis Command *************************
// 基础操作
std::string RedisWrapper::set(std::vector<std::string>& args) {
  return redis_set(args[1], args[2]);
}
std::string RedisWrapper::get(std::vector<std::string>& args) {
  return redis_get(args[1]);
}
std::string RedisWrapper::del(std::vector<std::string>& args) {
  return redis_del(args);
}
std::string RedisWrapper::incr(std::vector<std::string>& args) {
  return redis_incr(args[1]);
}

std::string RedisWrapper::decr(std::vector<std::string>& args) {
  return redis_decr(args[1]);
}

std::string RedisWrapper::expire(std::vector<std::string>& args) {
  return redis_expire(args[1], args[2]);
}

std::string RedisWrapper::ttl(std::vector<std::string>& args) {
  return redis_ttl(args[1]);
}

// 哈希操作
std::string RedisWrapper::hset(std::vector<std::string>& args) {
  // return redis_hset(args[1], args[2], args[3]);
  if (args.size() < 4 || (args.size() - 1) % 2 != 1) {
    return "-ERR wrong number of arguments for 'hset' command\r\n";
  }

  const std::string& key = args[1];
  std::vector<std::pair<std::string, std::string>> fieldValues;

  // 从第2个参数开始，每两个为一组 field-value
  for (size_t i = 2; i < args.size(); i += 2) {
    if (i + 1 >= args.size())
      break;  // 防止越界
    fieldValues.emplace_back(args[i], args[i + 1]);
  }
  return redis_hset_batch(key, fieldValues);
}

std::string RedisWrapper::hget(std::vector<std::string>& args) {
  return redis_hget(args[1], args[2]);
}

std::string RedisWrapper::hdel(std::vector<std::string>& args) {
  return redis_hdel(args[1], args[2]);
}

std::string RedisWrapper::hkeys(std::vector<std::string>& args) {
  return redis_hkeys(args[1]);
}

// 链表操作
std::string RedisWrapper::lpush(std::vector<std::string>& args) {
  return redis_lpush(args[1], args[2]);
}
std::string RedisWrapper::rpush(std::vector<std::string>& args) {
  return redis_rpush(args[1], args[2]);
}
std::string RedisWrapper::lpop(std::vector<std::string>& args) {
  return redis_lpop(args[1]);
}
std::string RedisWrapper::rpop(std::vector<std::string>& args) {
  return redis_rpop(args[1]);
}
std::string RedisWrapper::llen(std::vector<std::string>& args) {
  return redis_llen(args[1]);
}
std::string RedisWrapper::lrange(std::vector<std::string>& args) {
  int start = std::stoi(args[2]);
  int end = std::stoi(args[3]);

  return redis_lrange(args[1], start, end);
}

// 有序集合操作
std::string RedisWrapper::zadd(std::vector<std::string>& args) {
  return redis_zadd(args);
}

std::string RedisWrapper::zrem(std::vector<std::string>& args) {
  return redis_zrem(args);
}

std::string RedisWrapper::zrange(std::vector<std::string>& args) {
  return redis_zrange(args);
}

std::string RedisWrapper::zcard(std::vector<std::string>& args) {

  return redis_zcard(args[1]);
}

std::string RedisWrapper::zscore(std::vector<std::string>& args) {
  return redis_zscore(args[1], args[2]);
}
std::string RedisWrapper::zincrby(std::vector<std::string>& args) {
  return redis_zincrby(args[1], args[2], args[3]);
}

std::string RedisWrapper::zrank(std::vector<std::string>& args) {
  return redis_zrank(args[1], args[2]);
}

// 无序集合操作
std::string RedisWrapper::sadd(std::vector<std::string>& args) {
  return redis_sadd(args);
}

std::string RedisWrapper::srem(std::vector<std::string>& args) {
  return redis_srem(args);
}

std::string RedisWrapper::sismember(std::vector<std::string>& args) {
  return redis_sismember(args[1], args[2]);
}

std::string RedisWrapper::scard(std::vector<std::string>& args) {
  return redis_scard(args[1]);
}

std::string RedisWrapper::smembers(std::vector<std::string>& args) {
  return redis_smembers(args[1]);
}

void RedisWrapper::clear() {
  this->lsm->clear();
}
void RedisWrapper::flushall() {
  this->lsm->flush();
}

bool RedisWrapper::expire_hash_clean(const std::string& key, std::shared_lock<std::shared_mutex>& rlock) {
  auto expire_key = get_expire_key(key);
  auto expire_query = this->lsm->get(expire_key);

  // If there's an expire entry, check whether it's expired.
  if (expire_query.has_value()) {
    try {
      auto now = std::chrono::system_clock::now();
      auto now_time = std::chrono::system_clock::to_time_t(now);
      auto expire_time = std::stoll(expire_query.value());
      if (now_time >= expire_time) {
        // 整个哈希数据结构都过期了, 需要删除所有的字段
        // 先升级锁：释放读锁并获取写锁以执行删除操作
        rlock.unlock();                                        // 解锁读锁
        std::unique_lock<std::shared_mutex> wlock(redis_mtx);  // 写锁
        // Note: removing per-field keys is not implemented here; remove the main hash value and its expire entry.
        this->lsm->remove(key);
        this->lsm->remove(expire_key);
        return true;
      }
    } catch (const std::exception&) {
      // If expire value is malformed, treat it as not expired.
    }
  }
  return false;
}

bool RedisWrapper::expire_set_clean(const std::string& key, std::shared_lock<std::shared_mutex>& rlock) {
  std::string expire_key = get_expire_key(key);
  auto expire_query = this->lsm->get(expire_key);

  // If there's an expire entry, check whether it's expired.
  if (expire_query.has_value()) {
    try {
      auto now = std::chrono::system_clock::now();
      auto now_time = std::chrono::system_clock::to_time_t(now);
      auto expire_time = std::stoll(expire_query.value());
      if (now_time >= expire_time) {
        // set都过期了, 需要删除set
        // 先升级锁
        rlock.unlock();                                        // 解锁读锁
        std::unique_lock<std::shared_mutex> wlock(redis_mtx);  // 写锁
        this->lsm->remove(key);
        this->lsm->remove(expire_key);
        auto preffix = get_set_key_prefix(key);
        auto result_elem = this->lsm->lsm_iters_monotony_predicate(
            0, [&preffix](const std::string& elem) { return -elem.compare(0, preffix.size(), preffix); });
        if (result_elem.has_value()) {
          auto [elem_begin, elem_end] = result_elem.value();
          std::vector<std::string> remove_vec;
          for (; elem_begin != elem_end; ++elem_begin) {
            remove_vec.push_back(elem_begin->first);
          }
          this->lsm->remove_batch(remove_vec);
        }
        return true;
      }
    } catch (const std::exception&) {
      // If expire value is malformed, treat it as not expired.
    }
  }
  return false;
}

bool RedisWrapper::expire_zset_clean(const std::string& key, std::shared_lock<std::shared_mutex>& rlock) {
  std::string expire_key = get_expire_key(key);
  auto expire_query = this->lsm->get(expire_key);

  if (expire_query.has_value()) {
    try {
      auto now = std::chrono::system_clock::now();
      auto now_time = std::chrono::system_clock::to_time_t(now);
      auto expire_time = std::stoll(expire_query.value());
      if (now_time >= expire_time) {
        // zset expired -> remove zset meta and all related keys (score/elem)
        rlock.unlock();
        std::unique_lock<std::shared_mutex> wlock(redis_mtx);
        this->lsm->remove(key);
        this->lsm->remove(expire_key);
        auto preffix = get_zset_key_prefix(key);
        auto result_elem = this->lsm->lsm_iters_monotony_predicate(
            0, [&preffix](const std::string& elem) { return -elem.compare(0, preffix.size(), preffix); });
        if (result_elem.has_value()) {
          auto [elem_begin, elem_end] = result_elem.value();
          std::vector<std::string> remove_vec;
          for (; elem_begin != elem_end; ++elem_begin) {
            remove_vec.push_back(elem_begin->first);
          }
          this->lsm->remove_batch(remove_vec);
        }
        return true;
      }
    } catch (const std::exception&) {
      // malformed expire => treat as not expired
    }
  }
  return false;
}

bool RedisWrapper::expire_list_clean(const std::string& key, std::shared_lock<std::shared_mutex>& rlock) {
  auto expire_key = get_expire_key(key);
  auto expire_query = this->lsm->get(expire_key);

  if (expire_query.has_value()) {
    try {
      auto now = std::chrono::system_clock::now();
      auto now_time = std::chrono::system_clock::to_time_t(now);
      auto expire_time = std::stoll(expire_query.value());
      if (now_time >= expire_time) {
        rlock.unlock();
        std::unique_lock<std::shared_mutex> wlock(redis_mtx);
        this->lsm->remove(key);
        this->lsm->remove(expire_key);
        return true;
      }
    } catch (const std::exception&) {
      // malformed expire -> treat as not expired
    }
  }
  return false;
}

std::string get_zset_key_score(const std::string& key, const std::string& score) {
  std::ostringstream oss;
  oss << std::setw(TomlConfig::getInstance().getRedisSortedSetScoreLen()) << std::setfill('0') << score;

  std::string formatted_score = oss.str();

  std::string res = TomlConfig::getInstance().getRedisSortedSetPrefix() + key + "_SCORE_" + formatted_score;
  return res;
}

std::string get_zset_key_elem(const std::string& key, const std::string& elem) {
  return TomlConfig::getInstance().getRedisSortedSetPrefix() + key + "_ELEM_" + elem;
}

// Member wrappers declared in header
std::string RedisWrapper::get_zset_key_score(const std::string& key, const std::string& score) {
  std::ostringstream oss;
  oss << std::setw(TomlConfig::getInstance().getRedisSortedSetScoreLen()) << std::setfill('0') << score;
  return TomlConfig::getInstance().getRedisSortedSetPrefix() + key + "_SCORE_" + oss.str();
}

std::string RedisWrapper::get_zset_key_elem(const std::string& key, const std::string& elem) {
  return TomlConfig::getInstance().getRedisSortedSetPrefix() + key + "_ELEM_" + elem;
}

// *********************** Redis ***********************
// 基础操作
std::string RedisWrapper::redis_incr(const std::string& key) {
  std::unique_lock<std::shared_mutex> lock(redis_mtx);  // 写锁
  auto original_vale = this->lsm->get(key);
  if (!original_vale.has_value()) {
    this->lsm->put(key, "1");
    return "1";
  }
  auto new_value = std::to_string(std::stoll(original_vale.value()) + 1);
  this->lsm->put(key, new_value);
  return new_value;
}

std::string RedisWrapper::redis_decr(const std::string& key) {
  std::unique_lock<std::shared_mutex> lock(redis_mtx);  // 写锁
  auto original_vale = this->lsm->get(key);
  if (!original_vale.has_value()) {
    this->lsm->put(key, "-1");
    return "-1";
  }
  auto new_value = std::to_string(std::stoll(original_vale.value()) - 1);
  this->lsm->put(key, new_value);
  return new_value;
}

std::string RedisWrapper::redis_del(std::vector<std::string>& args) {
  std::unique_lock<std::shared_mutex> lock(redis_mtx);  // 写锁
  int del_count = 0;
  for (size_t i = 1; i < args.size(); ++i) {
    auto key = args[i];
    auto value = this->lsm->get(key);
    if (value.has_value()) {
      this->lsm->remove(key);
      del_count++;
    }
  }
  return ":" + std::to_string(del_count) + "\r\n";
}

std::string RedisWrapper::redis_expire(const std::string& key, std::string seconds_count) {
  std::unique_lock<std::shared_mutex> lock(redis_mtx);  // 写锁
  auto expire_key = get_expire_key(key);
  auto expire_time = get_expire_time(seconds_count);
  this->lsm->put(expire_key, expire_time);
  return ":1\r\n";  // 表示设置成功
}

std::string RedisWrapper::redis_set(std::string& key, std::string& value) {
  std::unique_lock<std::shared_mutex> lock(redis_mtx);  // 写锁
  this->lsm->put(key, value);
  std::string expire_key = get_expire_key(key);
  if (this->lsm->get(expire_key).has_value()) {
    this->lsm->remove(expire_key);
  }
  return "+OK\r\n";
}

std::string RedisWrapper::redis_get(std::string& key) {
  std::shared_lock<std::shared_mutex> rlock(redis_mtx);  // 读锁线判断是否过期

  // Fast path: try to get value first (most common case)
  auto value = this->lsm->get(key);
  if (!value.has_value()) {
    return "$-1\r\n";  // 键不存在
  }

  // Only check expiration if key exists
  auto expire_key = get_expire_key(key);
  auto expire_value = this->lsm->get(expire_key);

  if (expire_value.has_value()) {
    auto now = std::chrono::system_clock::now();
    auto now_time = std::chrono::system_clock::to_time_t(now);
    if (now_time >= std::stoll(expire_value.value())) {
      rlock.unlock();
      std::unique_lock<std::shared_mutex> wlock(redis_mtx);  // 写锁删除过期键值对
      this->lsm->remove(key);
      this->lsm->remove(expire_key);
      return "$-1\r\n";  // 表示键不存在
    }
  }

  return "$" + std::to_string(value->size()) + "\r\n" + value.value() + "\r\n";
}

std::string RedisWrapper::redis_ttl(std::string& key) {
  // ? 返回值的格式, 你需要查询 RESP 官方文档或者问 LLM
  std::shared_lock<std::shared_mutex> rlock(redis_mtx);  // 读锁线判断是否过期
  auto expire_key = get_expire_key(key);
  auto expire_value = this->lsm->get(expire_key);
  if (expire_value.has_value()) {
    auto now = std::chrono::system_clock::now();
    auto now_time = std::chrono::system_clock::to_time_t(now);
    auto expire_time = std::stoll(expire_value.value());
    if (now_time >= expire_time) {
      rlock.unlock();
      std::unique_lock<std::shared_mutex> wlock(redis_mtx);  // 写锁删除过期键值对
      this->lsm->remove(key);
      this->lsm->remove(expire_key);
      return ":-2\r\n";  // 表示键不存在
    } else {
      auto ttl = expire_time - now_time;
      return ":" + std::to_string(ttl) + "\r\n";  // 返回剩余过期时间
    }
  }
  return ":1\r\n";  // 表示键不存在
}

// 哈希操作
std::string RedisWrapper::redis_hset_batch(const std::string& key,
                                           std::vector<std::pair<std::string, std::string>>& field_value_pairs) {
  std::shared_lock<std::shared_mutex> rlock(redis_mtx);
  bool expired = expire_hash_clean(key, rlock);
  if (!expired) {
    rlock.unlock();
  }
  std::unique_lock<std::shared_mutex> wlock(redis_mtx);  // 写锁

  // Pre-allocate vectors for better performance
  std::vector<std::pair<std::string, std::string>> put_kvs;
  put_kvs.reserve(field_value_pairs.size() * 2 + 1);  // field keys + main key

  // 获取现有字段列表
  auto field_list_opt = lsm->get(key);
  std::vector<std::string> field_list = get_fields_from_hash_value(field_list_opt);
  std::unordered_set<std::string> existing_fields(field_list.begin(), field_list.end());

  int added_count = 0;

  // 批量处理字段 - collect all operations first
  for (const auto& [field, value] : field_value_pairs) {
    std::string field_key = get_hash_field_key(key, field);
    put_kvs.emplace_back(field_key, value);

    if (!existing_fields.count(field)) {
      field_list.push_back(field);
      existing_fields.insert(field);
      added_count++;
    }
  }

  // 更新字段列表
  put_kvs.emplace_back(key, get_hash_value_from_fields(field_list));

  // Execute all operations in batch
  lsm->put_batch(put_kvs);
  return ":" + std::to_string(added_count) + "\r\n";
}

std::string RedisWrapper::redis_hset(const std::string& key, const std::string& field, const std::string& value) {
  std::shared_lock<std::shared_mutex> rlock(redis_mtx);  // 读锁线判断是否过期
  bool expired = expire_hash_clean(key, rlock);
  if (!expired) {
    // 如果没有过期的话, expire_hash_clean 不会升级读锁, 这里
    rlock.unlock();
  }
  std::unique_lock<std::shared_mutex> wlock(redis_mtx);  // 写锁
  // 获取现有字段列表
  auto field_list_opt = lsm->get(key);
  std::vector<std::string> field_list = get_fields_from_hash_value(field_list_opt);
  std::string field_key = get_hash_field_key(key, field);
  lsm->put(field_key, value);
  int added_count = 0;
  // 如果字段不存在，则添加到字段列表中
  if (std::find(field_list.begin(), field_list.end(), field) == field_list.end()) {
    field_list.push_back(field);
    added_count = 1;
  }
  // 更新字段列表
  lsm->put(key, get_hash_value_from_fields(field_list));
  return ":" + std::to_string(added_count) + "\r\n";
}

std::string RedisWrapper::redis_hget(const std::string& key, const std::string& field) {
  std::shared_lock<std::shared_mutex> rlock(redis_mtx);  // 读锁线判断是否过期
  bool expired = expire_hash_clean(key, rlock);
  if (!expired) {
    // 如果没有过期的话, expire_hash_clean 不会升级读锁, 这里需要手动解锁
    rlock.unlock();
  }
  std::string field_key = get_hash_field_key(key, field);
  auto value = this->lsm->get(field_key);
  if (value.has_value()) {
    return "$" + std::to_string(value->size()) + "\r\n" + value.value() + "\r\n";
  }
  return "$-1\r\n";  // 表示字段不存在
}

std::string RedisWrapper::redis_hdel(const std::string& key, const std::string& field) {
  std::shared_lock<std::shared_mutex> rlock(redis_mtx);  // 读锁线判断是否过期
  bool expired = expire_hash_clean(key, rlock);
  if (!expired) {
    // 如果没有过期的话, expire_hash_clean 不会升级读锁, 这里需要手动解锁
    rlock.unlock();
  }
  std::unique_lock<std::shared_mutex> wlock(redis_mtx);  // 写锁
  // 获取现有字段列表
  auto field_list_opt = lsm->get(key);
  std::vector<std::string> field_list = get_fields_from_hash_value(field_list_opt);
  std::string field_key = get_hash_field_key(key, field);
  auto value = this->lsm->get(field_key);
  if (value.has_value()) {
    this->lsm->remove(field_key);
    // 从字段列表中移除该字段
    field_list.erase(std::remove(field_list.begin(), field_list.end(), field), field_list.end());
    // 更新字段列表
    lsm->put(key, get_hash_value_from_fields(field_list));
    return ":1\r\n";  // 表示删除成功
  }
  return ":0\r\n";  // 表示字段不存在
}

std::string RedisWrapper::redis_hkeys(const std::string& key) {
  std::shared_lock<std::shared_mutex> rlock(redis_mtx);  // 读锁线判断是否过期
  bool is_expired = expire_hash_clean(key, rlock);
  if (is_expired) {
    return "*0\r\n";
  }
  std::string result;
  // 获取现有字段列表
  auto field_list_opt = lsm->get(key);
  std::vector<std::string> field_list = get_fields_from_hash_value(field_list_opt);
  result += "*" + std::to_string(field_list.size()) + "\r\n";
  for (const auto& field : field_list) {
    result += "$" + std::to_string(field.size()) + "\r\n" + field + "\r\n";
  }
  return result;
}
// 链表操作
std::string RedisWrapper::redis_lpush(const std::string& key, const std::string& value) {
  std::shared_lock<std::shared_mutex> rlock(redis_mtx);  // 读锁
  bool is_expire = expire_list_clean(key, rlock);

  if (!is_expire) {
    // 如果过期了, 会执行清理操作, expire_list_clean 会升级读锁
    // 没有过期的话, 读锁仍然存在, 需要手动释放
    rlock.unlock();
  }
  std::unique_lock<std::shared_mutex> lock(redis_mtx);  // 写锁

  auto list_opt = lsm->get(key);
  std::string list_value = list_opt.value_or("");

  // Validate and clean existing data - remove trailing separators
  if (!list_value.empty()) {
    // Remove trailing separators to prevent data corruption
    while (!list_value.empty() && list_value.back() == TomlConfig::getInstance().getRedisListSeparator()) {
      list_value.pop_back();
    }

    if (!list_value.empty()) {
      list_value = value + TomlConfig::getInstance().getRedisListSeparator() + list_value;
    } else {
      list_value = value;
    }
  } else {
    list_value = value;
  }

  lsm->put(key, list_value);
  return ":" + std::to_string(split(list_value, TomlConfig::getInstance().getRedisListSeparator()).size()) + "\r\n";
}

std::string RedisWrapper::redis_rpush(const std::string& key, const std::string& value) {
  std::shared_lock<std::shared_mutex> rlock(redis_mtx);  // 读锁
  bool is_expire = expire_list_clean(key, rlock);

  if (!is_expire) {
    // 如果过期了, 会执行清理操作, expire_list_clean 会升级读锁
    // 没有过期的话, 读锁仍然存在, 需要手动释放
    rlock.unlock();
  }

  std::unique_lock<std::shared_mutex> lock(redis_mtx);  // 写锁

  auto list_opt = lsm->get(key);
  std::string list_value = list_opt.value_or("");

  // Validate and clean existing data - remove trailing separators
  if (!list_value.empty()) {
    // Remove trailing separators to prevent data corruption
    while (!list_value.empty() && list_value.back() == TomlConfig::getInstance().getRedisListSeparator()) {
      list_value.pop_back();
    }

    if (!list_value.empty()) {
      list_value = list_value + TomlConfig::getInstance().getRedisListSeparator() + value;
    } else {
      list_value = value;
    }
  } else {
    list_value = value;
  }

  lsm->put(key, list_value);
  return ":" + std::to_string(split(list_value, TomlConfig::getInstance().getRedisListSeparator()).size()) + "\r\n";
}

std::string RedisWrapper::redis_lpop(const std::string& key) {
  std::shared_lock<std::shared_mutex> rlock(redis_mtx);  // 读锁
  bool is_expire = expire_list_clean(key, rlock);

  if (is_expire) {
    return "$-1\r\n";
  }

  // 没过期的情况, 需要手动释放读锁
  rlock.unlock();                                       // 升级锁
  std::unique_lock<std::shared_mutex> lock(redis_mtx);  // 写锁

  auto list_opt = lsm->get(key);
  if (!list_opt.has_value()) {
    return "$-1\r\n";  // 表示链表不存在
  }

  std::vector<std::string> elements = split(list_opt.value(), TomlConfig::getInstance().getRedisListSeparator());
  if (elements.empty()) {
    return "$-1\r\n";  // 表示链表为空
  }

  std::string value = elements.front();
  elements.erase(elements.begin());

  if (elements.empty()) {
    lsm->remove(key);
  } else {
    lsm->put(key, join(elements, TomlConfig::getInstance().getRedisListSeparator()));
  }
  return "$" + std::to_string(value.size()) + "\r\n" + value + "\r\n";
}

std::string RedisWrapper::redis_rpop(const std::string& key) {
  std::shared_lock<std::shared_mutex> rlock(redis_mtx);  // 读锁
  bool is_expire = expire_list_clean(key, rlock);

  if (is_expire) {
    return "$-1\r\n";
  }

  // 没过期的情况, 需要手动释放读锁
  rlock.unlock();                                       // 升级锁
  std::unique_lock<std::shared_mutex> lock(redis_mtx);  // 写锁

  auto list_opt = lsm->get(key);
  if (!list_opt.has_value()) {
    return "$-1\r\n";  // 表示链表不存在
  }

  std::vector<std::string> elements = split(list_opt.value(), TomlConfig::getInstance().getRedisListSeparator());
  if (elements.empty()) {
    return "$-1\r\n";  // 表示链表为空
  }

  std::string value = elements.back();
  elements.pop_back();

  if (elements.empty()) {
    lsm->remove(key);
  } else {
    lsm->put(key, join(elements, TomlConfig::getInstance().getRedisListSeparator()));
  }
  return "$" + std::to_string(value.size()) + "\r\n" + value + "\r\n";
}

std::string RedisWrapper::redis_llen(const std::string& key) {
  std::shared_lock<std::shared_mutex> rlock(redis_mtx);  // 读锁
  bool is_expired = expire_list_clean(key, rlock);

  if (is_expired) {
    return ":0\r\n";
  }

  auto list_opt = lsm->get(key);
  if (!list_opt.has_value()) {
    return ":0\r\n";  // 表示链表不存在
  }

  // Clean the data by removing trailing separators before splitting
  std::string clean_data = list_opt.value();
  while (!clean_data.empty() && clean_data.back() == TomlConfig::getInstance().getRedisListSeparator()) {
    clean_data.pop_back();
  }

  std::vector<std::string> elements = split(clean_data, TomlConfig::getInstance().getRedisListSeparator());
  return ":" + std::to_string(elements.size()) + "\r\n";
}

std::string RedisWrapper::redis_lrange(const std::string& key, int start, int stop) {
  std::shared_lock<std::shared_mutex> rlock(redis_mtx);  // 读锁
  bool is_expire = expire_list_clean(key, rlock);

  if (is_expire) {
    return "*0\r\n";
  }

  auto list_opt = lsm->get(key);
  if (!list_opt.has_value()) {
    return "*0\r\n";  // 表示链表不存在
  }

  // Clean the data by removing trailing separators before splitting
  std::string clean_data = list_opt.value();
  while (!clean_data.empty() && clean_data.back() == TomlConfig::getInstance().getRedisListSeparator()) {
    clean_data.pop_back();
  }

  std::vector<std::string> elements = split(clean_data, TomlConfig::getInstance().getRedisListSeparator());
  if (elements.empty()) {
    return "*0\r\n";  // 表示链表为空
  }

  if (start < 0)
    start += elements.size();
  if (stop < 0)
    stop += elements.size();
  if (start < 0)
    start = 0;
  if (stop >= elements.size())
    stop = elements.size() - 1;
  if (start > stop)
    return "*0\r\n";

  std::ostringstream oss;
  oss << "*" << (stop - start + 1) << "\r\n";
  for (int i = start; i <= stop; ++i) {
    oss << "$" << elements[i].size() << "\r\n" << elements[i] << "\r\n";
  }
  return oss.str();
}

std::string RedisWrapper::redis_zadd(std::vector<std::string>& args) {
  std::string key = args[1];
  std::shared_lock<std::shared_mutex> rlock(redis_mtx);
  bool is_expired = expire_zset_clean(key, rlock);

  if (!is_expired) {
    rlock.unlock();
  }
  std::unique_lock<std::shared_mutex> lock(redis_mtx);  // 写锁

  std::vector<std::pair<std::string, std::string>> put_kvs;
  std::vector<std::string> remove_keys;

  // Pre-check if zset exists
  auto zset_prefix = get_zset_key_prefix(key);
  if (!lsm->get(zset_prefix).has_value()) {
    put_kvs.emplace_back(zset_prefix, "1");  // Mark zset as existing
  }

  // Pre-check existing elements in batch
  std::vector<std::string> elem_keys;
  for (size_t i = 2; i < args.size(); i += 2) {
    elem_keys.push_back(get_zset_key_elem(key, args[i + 1]));
  }

  auto existing_elems = lsm->get_batch(elem_keys);

  int added_count = 0;
  size_t elem_idx = 0;
  for (size_t i = 2; i < args.size(); i += 2) {
    std::string score = args[i];
    std::string elem = args[i + 1];
    std::string key_score = get_zset_key_score(key, score);
    std::string key_elem = elem_keys[elem_idx++];

    auto query_elem = existing_elems[elem_idx - 1].second;

    if (query_elem.has_value()) {
      std::string original_score = query_elem.value();
      if (original_score == score) {
        continue;  // No update needed
      }
      // Remove old score mapping
      std::string original_key_score = get_zset_key_score(key, original_score);
      remove_keys.push_back(original_key_score);
    }

    put_kvs.emplace_back(key_score, elem);
    put_kvs.emplace_back(key_elem, score);
    added_count++;
  }

  if (!remove_keys.empty()) {
    lsm->remove_batch(remove_keys);
  }
  if (!put_kvs.empty()) {
    lsm->put_batch(put_kvs);
  }

  return ":" + std::to_string(added_count) + "\r\n";
}

std::string RedisWrapper::redis_zrem(std::vector<std::string>& args) {
  std::string key = args[1];
  std::shared_lock<std::shared_mutex> rlock(redis_mtx);  // 读锁
  bool is_expired = expire_zset_clean(key, rlock);

  if (!is_expired) {
    // not expired: release shared lock and continue
    rlock.unlock();
  }
  // otherwise expire_zset_clean already removed the zset and released the lock; proceed to write-lock
  std::unique_lock<std::shared_mutex> lock(redis_mtx);  // 写锁

  int removed_count = 0;
  for (size_t i = 2; i < args.size(); ++i) {
    std::string elem = args[i];
    std::string key_elem = get_zset_key_elem(key, elem);

    auto query_elem = lsm->get(key_elem);
    if (query_elem.has_value()) {
      std::string score = query_elem.value();
      std::string key_score = get_zset_key_score(key, score);
      lsm->remove(key_elem);
      lsm->remove(key_score);
      removed_count++;
    }
  }

  return ":" + std::to_string(removed_count) + "\r\n";
}

std::string RedisWrapper::redis_zrange(std::vector<std::string>& args) {
  std::string key = args[1];
  int start = std::stoi(args[2]);
  int stop = std::stoi(args[3]);

  std::shared_lock<std::shared_mutex> rlock(redis_mtx);  // 读锁
  bool is_expired = expire_zset_clean(key, rlock);

  if (is_expired) {
    return "*0\r\n";
  }

  // 范围查询: 按照 score 查询就能满足 zrange 的顺序
  std::string preffix_score = get_zset_score_prefix(key);
  auto result_elem = this->lsm->lsm_iters_monotony_predicate(
      0, [&preffix_score](const std::string& elem) { return -elem.compare(0, preffix_score.size(), preffix_score); });

  if (!result_elem.has_value()) {
    return "*0\r\n";
  }

  auto [elem_begin, elem_end] = result_elem.value();
  std::vector<std::pair<std::string, std::string>> elements;
  for (; elem_begin != elem_end; ++elem_begin) {
    std::string key_score = elem_begin->first;
    std::string elem = elem_begin->second;
    std::string score = get_zset_score_item(key_score);
    elements.emplace_back(score, elem);
  }

  if (start < 0)
    start += elements.size();
  if (stop < 0)
    stop += elements.size();
  if (start < 0)
    start = 0;
  if (stop >= elements.size())
    stop = elements.size() - 1;
  if (start > stop)
    return "*0\r\n";

  std::ostringstream oss;
  oss << "*" << (stop - start + 1) << "\r\n";
  for (int i = start; i <= stop; ++i) {
    oss << "$" << elements[i].second.size() << "\r\n" << elements[i].second << "\r\n";
  }
  return oss.str();
}

std::string RedisWrapper::redis_zcard(const std::string& key) {
  std::shared_lock<std::shared_mutex> rlock(redis_mtx);  // 读锁
  bool is_expired = expire_zset_clean(key, rlock);

  if (is_expired) {
    return ":0\r\n";
  }

  // key_score 和 key_elem 是一对, 所以只需要一个即可
  std::string preffix = get_zset_score_prefix(key);
  auto result_elem = this->lsm->lsm_iters_monotony_predicate(
      0, [&preffix](const std::string& elem) { return -elem.compare(0, preffix.size(), preffix); });

  if (!result_elem.has_value()) {
    return ":0\r\n";
  }

  auto [elem_begin, elem_end] = result_elem.value();
  int count = 0;
  while (elem_begin != elem_end) {
    count++;
    ++elem_begin;
  }

  return ":" + std::to_string(count) + "\r\n";
}

std::string RedisWrapper::redis_zscore(const std::string& key, const std::string& elem) {
  std::shared_lock<std::shared_mutex> rlock(redis_mtx);  // 读锁
  bool is_expired = expire_zset_clean(key, rlock);

  if (is_expired) {
    return "$-1\r\n";
  }

  std::string key_elem = get_zset_key_elem(key, elem);
  auto query_elem = lsm->get(key_elem);

  if (query_elem.has_value()) {
    return "$" + std::to_string(query_elem.value().size()) + "\r\n" + query_elem.value() + "\r\n";
  } else {
    return "$-1\r\n";  // 表示成员不存在
  }
}

std::string RedisWrapper::redis_zincrby(const std::string& key, const std::string& increment, const std::string& elem) {
  std::shared_lock<std::shared_mutex> rlock(redis_mtx);  // 读锁
  bool is_expired = expire_zset_clean(key, rlock);

  if (!is_expired) {
    rlock.unlock();
  }
  std::unique_lock<std::shared_mutex> lock(redis_mtx);  // 写锁

  std::string key_elem = get_zset_key_elem(key, elem);
  auto query_elem = lsm->get(key_elem);

  uint64_t new_score;
  if (query_elem.has_value()) {
    std::string original_score = query_elem.value();
    new_score = std::stol(original_score) + std::stod(increment);
    std::string original_key_score = get_zset_key_score(key, original_score);
    lsm->remove(original_key_score);
  } else {
    // 如果查询不到, 则相当于新建
    new_score = std::stod(increment);
  }

  std::string new_score_str = std::to_string(new_score);
  std::string key_score = get_zset_key_score(key, new_score_str);

  lsm->put(key_elem, new_score_str);
  lsm->put(key_score, elem);

  return ":" + new_score_str + "\r\n";
}

std::string RedisWrapper::redis_zrank(const std::string& key, const std::string& elem) {
  std::shared_lock<std::shared_mutex> rlock(redis_mtx);  // 读锁
  bool is_expired = expire_zset_clean(key, rlock);

  if (is_expired) {
    return "$-1\r\n";
  }

  // 获取元素对应的 score
  std::string key_elem = get_zset_key_elem(key, elem);
  auto query_elem = lsm->get(key_elem);

  if (!query_elem.has_value()) {
    return "$-1\r\n";  // 表示成员不存在
  }

  std::string score = query_elem.value();
  std::string key_score = get_zset_key_score(key, score);

  // 获取有序集合的前缀
  std::string preffix_score = get_zset_key_prefix(key);
  auto result_elem = this->lsm->lsm_iters_monotony_predicate(
      0, [&preffix_score](const std::string& elem) { return -elem.compare(0, preffix_score.size(), preffix_score); });

  if (!result_elem.has_value()) {
    return "$-1\r\n";
  }

  auto [elem_begin, elem_end] = result_elem.value();
  int rank = 0;
  for (; elem_begin != elem_end; ++elem_begin) {
    if (elem_begin->first == key_score) {
      return ":" + std::to_string(rank) + "\r\n";
    }
    rank++;
  }

  return "$-1\r\n";  // 表示成员不存在
}

std::string RedisWrapper::redis_sadd(std::vector<std::string>& args) {
  std::string key = args[1];
  std::shared_lock<std::shared_mutex> rlock(redis_mtx);
  bool is_expired = expire_set_clean(key, rlock);

  if (!is_expired) {
    rlock.unlock();
  }

  std::unique_lock<std::shared_mutex> lock(redis_mtx);  // 写锁

  // Pre-check existing members in batch
  std::vector<std::string> member_keys;
  member_keys.reserve(args.size() - 2);
  for (size_t i = 2; i < args.size(); ++i) {
    member_keys.push_back(get_set_member_key(key, args[i]));
  }

  // Batch check existing members
  auto existing_results = lsm->get_batch(member_keys);

  std::vector<std::pair<std::string, std::string>> put_kvs;
  put_kvs.reserve(args.size() - 1);  // Conservative estimate

  int added_count = 0;
  for (size_t i = 2; i < args.size(); ++i) {
    if (!existing_results[i-2].second.has_value()) {  // Member doesn't exist
      put_kvs.emplace_back(member_keys[i-2], get_set_member_value());
      added_count++;
    }
  }

  // 更新集合大小
  auto key_query = lsm->get(key);
  int set_size = added_count;
  if (key_query.has_value()) {
    try {
      auto prev_size = std::stoi(key_query.value());
      set_size += prev_size;
    } catch (...) {
      // Handle malformed size
    }
  }
  put_kvs.emplace_back(key, std::to_string(set_size));

  if (!put_kvs.empty()) {
    lsm->put_batch(put_kvs);
  }
  return ":" + std::to_string(added_count) + "\r\n";
}

std::string RedisWrapper::redis_srem(std::vector<std::string>& args) {
  int removed_count = 0;

  std::string key = args[1];
  std::vector<std::string> members;
  for (size_t i = 2; i < args.size(); ++i) {
    members.push_back(args[i]);
  }

  {
    std::unique_lock<std::shared_mutex> lock(redis_mtx);
    for (const auto& member : members) {
      std::string member_key = get_set_member_key(key, member);
      if (lsm->get(member_key).has_value()) {
        lsm->remove(member_key);
        removed_count++;
      }
    }
  }

  // Update the stored set size key if present
  {
    std::unique_lock<std::shared_mutex> lock(redis_mtx);
    auto size_opt = lsm->get(key);
    if (size_opt.has_value()) {
      try {
        int prev = std::stoi(size_opt.value());
        int new_size = std::max(0, prev - removed_count);
        if (new_size > 0) {
          lsm->put(key, std::to_string(new_size));
        } else {
          // remove size key when empty
          lsm->remove(key);
        }
      } catch (...) {
        // ignore malformed size value
      }
    }
  }

  return ":" + std::to_string(removed_count) + "\r\n";
}

std::string RedisWrapper::redis_sismember(const std::string& key, const std::string& member) {
  std::shared_lock<std::shared_mutex> rlock(redis_mtx);
  std::string member_key = get_set_member_key(key, member);
  auto value = this->lsm->get(member_key);
  if (value.has_value()) {
    return ":1\r\n";
  }
  return ":0\r\n";
}

std::string RedisWrapper::redis_scard(const std::string& key) {
  std::shared_lock<std::shared_mutex> rlock(redis_mtx);
  auto value = this->lsm->get(key);
  if (value.has_value()) {
    return ":" + std::to_string(std::stoi(value.value())) + "\r\n";
  }
  return ":0\r\n";
}

std::string RedisWrapper::redis_smembers(const std::string& key) {
  // Return all members of the set stored under `key`.
  std::shared_lock<std::shared_mutex> rlock(redis_mtx);
  bool is_expired = expire_set_clean(key, rlock);
  if (is_expired) {
    return "*0\r\n";
  }

  std::string preffix = get_set_member_prefix(key);
  // iterate over keys with this prefix
  auto result = lsm->lsm_iters_monotony_predicate(
      0, [&preffix](const std::string& elem) { return -elem.compare(0, preffix.size(), preffix); });
  if (!result.has_value()) {
    return "*0\r\n";
  }
  auto [begin, end] = result.value();
  std::vector<std::string> members;
  for (auto it = begin; it != end; ++it) {
    const std::string& fullkey = it->first;
    if (fullkey.size() > preffix.size()) {
      members.push_back(fullkey.substr(preffix.size()));
    }
  }

  std::string out = "*" + std::to_string(members.size()) + "\r\n";
  for (const auto& m : members) {
    out += "$" + std::to_string(m.size()) + "\r\n" + m + "\r\n";
  }
  return out;
}
}  // namespace tiny_lsm