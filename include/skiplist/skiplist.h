#pragma once
#include <sys/types.h>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <shared_mutex>
#include <string>
#include <tuple>
#include <utility>
#include <vector>
#include "../iterator/iterator.h"

namespace tiny_lsm {

/**
 * @brief Skip list node structure
 *
 * Represents a node in the skip list, containing key, value, transaction id, and multi-level forward/backward pointers.
 */
struct SkipListNode {
  std::string key_;                                     ///< Key stored in the node
  std::string value_;                                   ///< Value stored in the node
  uint64_t tranc_id_;                                   ///< Transaction id
  std::vector<std::shared_ptr<SkipListNode>> forward_;  ///< Array of forward pointers for each level
  std::vector<std::weak_ptr<SkipListNode>> backward_;   ///< Array of backward pointers for each level

  /**
   * @brief Construct a skip list node
   * @param k Key
   * @param v Value
   * @param level Number of levels for this node
   * @param tranc_id Transaction id
   */
  SkipListNode(const std::string& k, const std::string& v, int level, uint64_t tranc_id)
      : key_(k),
        value_(v),
        forward_(level, nullptr),
        backward_(level, std::weak_ptr<SkipListNode>()),
        tranc_id_(tranc_id) {}

  /**
   * @brief Set the backward pointer at a specific level
   * @param level Level
   * @param node Node to point to
   */
  void set_backward(int level, std::shared_ptr<SkipListNode> node) {
    backward_[level] = std::weak_ptr<SkipListNode>(node);
  }

  /// Node equality comparison
  bool operator==(const SkipListNode& other) const {
    return key_ == other.key_ && value_ == other.value_ && tranc_id_ == other.tranc_id_;
  }
  /// Node inequality comparison
  bool operator!=(const SkipListNode& other) const { return !(*this == other); }
  /// Node less-than comparison (key first, if key equal, larger tranc_id is higher priority)
  bool operator<(const SkipListNode& other) const {
    if (key_ == other.key_) {
      return tranc_id_ > other.tranc_id_;
    }
    return key_ < other.key_;
  }
  /// Node greater-than comparison (key first, if key equal, larger tranc_id is higher priority)
  bool operator>(const SkipListNode& other) const {
    if (key_ == other.key_) {
      return tranc_id_ < other.tranc_id_;
    }
    return key_ > other.key_;
  }
};

/**
 * @brief Skip list iterator
 *
 * Used to traverse elements of the SkipList, supports forward traversal and basic iterator operations.
 */
class SkipListIterator : public BaseIterator {
 public:
  /**
   * @brief Constructor, specify the starting node
   * @param node Pointer to the starting node
   */
  SkipListIterator(std::shared_ptr<SkipListNode> node) : current(node) {}

  /**
   * @brief Default constructor for an empty iterator
   */
  SkipListIterator() : current(nullptr), lock(nullptr) {}

  /**
   * @brief Pre-increment, move to the next node
   */
  virtual BaseIterator& operator++() override;
  /**
   * @brief Check if two iterators are equal
   */
  virtual bool operator==(const BaseIterator& other) const override;
  /**
   * @brief Check if two iterators are not equal
   */
  virtual bool operator!=(const BaseIterator& other) const override;
  /**
   * @brief Dereference, get the value of the current node
   */
  virtual value_type operator*() const override;
  /**
   * @brief Get the iterator type
   */
  virtual IteratorType get_type() const override;
  /**
   * @brief Check if this is an end iterator
   */
  virtual bool is_end() const override;
  /**
   * @brief Check if the iterator is valid
   */
  virtual bool is_valid() const override;
  /**
   * @brief Get the key of the current node
   */
  std::string get_key() const;
  /**
   * @brief Get the value of the current node
   */
  std::string get_value() const;
  /**
   * @brief Get the transaction id of the current node
   */
  uint64_t get_tranc_id() const override;

 private:
  std::shared_ptr<SkipListNode> current;                      ///< Current node
  std::shared_ptr<std::shared_lock<std::shared_mutex>> lock;  ///< Holds a read lock for the lifetime of the iterator
};

/**
 * @brief SkipList data structure
 *
 * Supports efficient ordered insert, search, delete, multi-version (tranc_id), and range traversal.
 */
class SkipList {
 private:
  std::shared_ptr<SkipListNode> head;  ///< Head node of the skip list, does not store data, used for traversal
  int max_level;                       ///< Maximum number of levels in the skip list
  int current_level;                   ///< Current actual number of levels in the skip list
  size_t size_bytes = 0;               ///< Current memory usage in bytes
  // std::shared_mutex rw_mutex; // ! This lock is currently redundant, can be controlled at a higher level. Consider fine-grained locking in the future.

  std::uniform_int_distribution<> dis_01;
  std::uniform_int_distribution<> dis_level;
  std::mt19937 gen;

 private:
  /**
   * @brief Generate a random level for a new node
   * @return The level for the new node
   */
  int random_level();

 public:
  /**
   * @brief Constructor, initialize the skip list
   * @param max_lvl Maximum number of levels, default is 16
   */
  SkipList(int max_lvl = 16);

  /**
   * @brief Destructor, make sure no other thread is accessing
   */
  ~SkipList() = default;

  /**
   * @brief Insert or update a key-value pair
   * @param key Key
   * @param value Value
   * @param tranc_id Transaction id
   * @note tranc_id is not checked here, upper layer should ensure its validity
   */
  void put(const std::string& key, const std::string& value, uint64_t tranc_id);

  /**
   * @brief Search for the value corresponding to a key
   * @param key Key
   * @param tranc_id Transaction id (0 means no transaction, otherwise only finds tranc_id <= given value)
   * @return If found, returns the corresponding iterator, otherwise end()
   */
  SkipListIterator get(const std::string& key, uint64_t tranc_id);

  /**
   * @brief Remove a key-value pair (actual removal)
   * @param key Key
   * @note LSM should use put with empty value to indicate deletion
   */
  void remove(const std::string& key);

  /**
   * @brief Flush the skip list data, return a sorted list of key-value pairs
   * @return Sorted list of (key, value, tranc_id)
   */
  std::vector<std::tuple<std::string, std::string, uint64_t>> flush();

  /**
   * @brief Get the current memory usage of the skip list (in bytes)
   * @return Number of bytes
   */
  size_t get_size();

  /**
   * @brief Clear the skip list and free memory
   */
  void clear();

  /**
   * @brief Get the begin iterator of the skip list
   * @return Iterator to the first element
   */
  SkipListIterator begin();

  /**
   * @brief Get the begin iterator for a given prefix
   * @param preffix Prefix
   * @return Iterator to the first matching element
   */
  SkipListIterator begin_preffix(const std::string& preffix);

  /**
   * @brief Get the end iterator of the skip list
   * @return End iterator
   */
  SkipListIterator end();

  /**
   * @brief Get the end iterator for a given prefix
   * @param preffix Prefix
   * @return End iterator
   */
  SkipListIterator end_preffix(const std::string& preffix);

  /**
   * @brief Range predicate traversal, return iterator range that satisfies the predicate
   * @param predicate Monotonic predicate
   * @return (begin, end) iterator pair
   */
  std::optional<std::pair<SkipListIterator, SkipListIterator>> iters_monotony_predicate(
      std::function<int(const std::string&)> predicate);

  /**
   * @brief Print the skip list structure (for debugging)
   */
  void print_skiplist();
};
}  // namespace tiny_lsm