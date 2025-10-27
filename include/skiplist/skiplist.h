#pragma once
/**
 * @file skiplist.h
 * @brief Skip list implementation for in-memory key-value storage
 * @details Provides a concurrent skip list data structure with transaction support
 *          for the LSM-Tree storage engine
 */
#include <sys/types.h>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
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
 * @struct SkipListNode
 * @brief Node structure for skip list implementation
 * @details Represents a single node in the skip list with key-value pair,
 *          transaction ID, and forward/backward pointers for multiple levels
 */
struct SkipListNode {
  std::string key_;                                     ///< Key stored in the node
  std::string value_;                                   ///< Value stored in the node
  uint64_t tranc_id_;                                   ///< Transaction ID
  std::vector<std::shared_ptr<SkipListNode>> forward_;  ///< Array of forward pointers to next nodes at different levels
  std::vector<std::weak_ptr<SkipListNode>>
      backward_;  ///< Array of backward pointers to previous nodes at different levels
  /**
   * @brief Constructor for SkipListNode
   * @param k Key string
   * @param v Value string
   * @param level Number of levels for forward/backward pointers
   * @param tranc_id Transaction ID
   */
  SkipListNode(const std::string& k, const std::string& v, int level, uint64_t tranc_id)
      : key_(k),
        value_(v),
        forward_(level, nullptr),
        backward_(level, std::weak_ptr<SkipListNode>()),
        tranc_id_(tranc_id) {}

  /**
   * @brief Set backward pointer at specified level
   * @param level Level index
   * @param node Node to set as backward pointer
   */
  void set_backward(int level, std::shared_ptr<SkipListNode> node) {
    backward_[level] = std::weak_ptr<SkipListNode>(node);
  }

  /**
   * @brief Equality operator
   * @param other Node to compare with
   * @return true if nodes are equal, false otherwise
   */
  bool operator==(const SkipListNode& other) const {
    return key_ == other.key_ && value_ == other.value_ && tranc_id_ == other.tranc_id_;
  }

  /**
   * @brief Inequality operator
   * @param other Node to compare with
   * @return true if nodes are not equal, false otherwise
   */
  bool operator!=(const SkipListNode& other) const { return !(*this == other); }

  /**
   * @brief Less-than operator for node comparison
   * @param other Node to compare with
   * @return true if this node is less than other, false otherwise
   * @note When keys are equal, nodes with larger transaction ID have higher priority
   */
  bool operator<(const SkipListNode& other) const {
    if (key_ == other.key_) {
      // When keys are equal, larger transaction ID has higher priority
      return tranc_id_ > other.tranc_id_;
    }
    return key_ < other.key_;
  }

  /**
   * @brief Greater-than operator for node comparison
   * @param other Node to compare with
   * @return true if this node is greater than other, false otherwise
   * @note When keys are equal, nodes with smaller transaction ID have lower priority
   */
  bool operator>(const SkipListNode& other) const {
    if (key_ == other.key_) {
      // When keys are equal, smaller transaction ID has lower priority
      return tranc_id_ < other.tranc_id_;
    }
    return key_ > other.key_;
  }
};

/**
 * @class SkipListIterator
 * @brief Iterator for traversing skip list nodes
 * @details Provides forward iteration capabilities for skip list nodes with
 *          transaction visibility support
 */
class SkipListIterator : public BaseIterator {
 public:
  /**
   * @brief Constructor with node
   * @param node Starting node for iteration
   */
  SkipListIterator(std::shared_ptr<SkipListNode> node) : current(node) {}

  /**
   * @brief Default constructor (empty iterator)
   */
  SkipListIterator() : current(nullptr), lock(nullptr) {}

  /**
   * @brief Pre-increment operator
   * @return Reference to this iterator after increment
   */
  virtual BaseIterator& operator++() override;

  /**
   * @brief Equality operator
   * @param other Iterator to compare with
   * @return true if iterators are equal, false otherwise
   */
  virtual bool operator==(const BaseIterator& other) const override;

  /**
   * @brief Inequality operator
   * @param other Iterator to compare with
   * @return true if iterators are not equal, false otherwise
   */
  virtual bool operator!=(const BaseIterator& other) const override;

  /**
   * @brief Dereference operator
   * @return Current key-value pair
   */
  virtual value_type operator*() const override;

  /**
   * @brief Get iterator type
   * @return Iterator type enumeration
   */
  virtual IteratorType get_type() const override;

  /**
   * @brief Check if iterator is at end
   * @return true if at end, false otherwise
   */
  virtual bool is_end() const override;

  /**
   * @brief Check if iterator is valid
   * @return true if valid, false otherwise
   */
  virtual bool is_valid() const override;

  /**
   * @brief Get current key
   * @return Key string
   */
  std::string get_key() const;

  /**
   * @brief Get current value
   * @return Value string
   */
  std::string get_value() const;

  /**
   * @brief Get transaction ID of current node
   * @return Transaction ID
   */
  uint64_t get_tranc_id() const override;

 private:
  std::shared_ptr<SkipListNode> current;                      ///< Current node being iterated
  std::shared_ptr<std::shared_lock<std::shared_mutex>> lock;  ///< Read lock held during iteration
};

/**
 * @class SkipList
 * @brief Concurrent skip list implementation for ordered key-value storage
 * @details Implements a probabilistic data structure that provides O(log n)
 *          search complexity with transaction support
 */
class SkipList {
 private:
  std::shared_ptr<SkipListNode> head;  ///< Head node of the skip list (doesn't store actual data, used for traversal)
  int max_level;                       ///< Maximum number of levels in the skip list (limits height)
  int current_level;                   ///< Current actual number of levels in the skip list (changes dynamically)
  size_t size_bytes = 0;               ///< Current memory usage of the skip list in bytes (for memory tracking)
  // std::shared_mutex rw_mutex; // ! This lock appears redundant, controlled at upper level,
  // consider whether fine-grained locking is needed in the future

  std::uniform_int_distribution<> dis_01;
  std::uniform_int_distribution<> dis_level;
  std::mt19937 gen;

  /**
   * @brief Generate random level for new node
   * @return Random level number
   */
  int random_level();

 public:
  /**
   * @brief Constructor for SkipList
   * @param max_lvl Maximum level for the skip list (default: 16)
   */
  SkipList(int max_lvl = 16);

  /**
   * @brief Destructor for SkipList
   * @details Disconnects all nodes before cleanup to avoid stack overflow
   *          during shared_ptr destruction
   */
  ~SkipList() {
    // Disconnect all nodes before cleanup to avoid stack overflow in case of
    // deep recursion during shared_ptr destruction
    auto current = head;
    while (current && current->forward_[0]) {
      auto next = current->forward_[0];
      // Clear all forward_ pointers of the current node
      for (size_t i = 0; i < current->forward_.size(); ++i) {
        current->forward_[i].reset();
      }
      current = next;
    }

    // Finally clear the head
    head.reset();
  }

  /**
   * @brief Insert or update key-value pair
   * @param key Key to insert/update
   * @param value Value to store
   * @param tranc_id Transaction ID
   * @note No transaction ID validation is performed here, ensured by upper layer
   */
  void put(const std::string& key, const std::string& value, uint64_t tranc_id);

  /**
   * @brief Search for value by key
   * @param key Key to search for
   * @param tranc_id Transaction ID for visibility (0 means no transaction active)
   * @return Iterator pointing to the found node or end iterator
   * @note Transaction ID of 0 means no transaction is active, otherwise only
   *       values with transaction ID <= tranc_id are visible
   */
  SkipListIterator get(const std::string& key, uint64_t tranc_id);

  /**
   * @brief Remove key-value pair from skip list
   * @param key Key to remove
   * @note This is the actual remove operation for the skip list itself.
   *       LSM should use put with empty value to represent deletion
   */
  void remove(const std::string& key);

  /**
   * @brief Flush skip list data and return sorted key-value pairs
   * @return Vector of tuples containing (key, value, transaction_id)
   * @note Value is a tuple of actual value and transaction ID
   */
  std::vector<std::tuple<std::string, std::string, uint64_t>> flush();

  /**
   * @brief Get total size of skip list
   * @return Size in bytes
   */
  size_t get_size();

  /**
   * @brief Clear skip list and release memory
   */
  void clear();

  /**
   * @brief Get begin iterator
   * @return Iterator pointing to first element
   */
  SkipListIterator begin();

  /**
   * @brief Get begin iterator for prefix matching
   * @param preffix Prefix to match
   * @return Iterator pointing to first element with matching prefix
   */
  SkipListIterator begin_preffix(const std::string& preffix);

  /**
   * @brief Get end iterator
   * @return Iterator pointing past the last element
   */
  SkipListIterator end();

  /**
   * @brief Get end iterator for prefix matching
   * @param preffix Prefix to match
   * @return Iterator pointing past the last element with matching prefix
   */
  SkipListIterator end_preffix(const std::string& preffix);

  /**
   * @brief Get iterators based on predicate function
   * @param predicate Function to filter elements
   * @return Optional pair of iterators (begin, end) or nullopt if no matches
   */
  std::optional<std::pair<SkipListIterator, SkipListIterator>> iters_monotony_predicate(
      std::function<int(const std::string&)> predicate);

  /**
   * @brief Print skip list structure for debugging
   */
  void print_skiplist();
};
}  // namespace tiny_lsm