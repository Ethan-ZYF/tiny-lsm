#include "../../include/skiplist/skiplist.h"
#include <cstdint>
#include <iostream>
#include <memory>
#include <spdlog/spdlog.h>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace tiny_lsm {

// ************************ SkipListIterator ************************
BaseIterator &SkipListIterator::operator++() {
  // TODO: Lab1.2 任务：实现SkipListIterator的++操作符
  if (current) {
    current = current->forward_[0];
  }
  return *this;
}

bool SkipListIterator::operator==(const BaseIterator &other) const {
  // TODO: Lab1.2 任务：实现SkipListIterator的==操作符
  if (other.get_type() != IteratorType::SkipListIterator)
    return false;
  const auto &other_iter = static_cast<const SkipListIterator &>(other);
  return current == other_iter.current;
}

bool SkipListIterator::operator!=(const BaseIterator &other) const {
  // TODO: Lab1.2 任务：实现SkipListIterator的!=操作符
  return !(*this == other);
}

SkipListIterator::value_type SkipListIterator::operator*() const {
  // TODO: Lab1.2 任务：实现SkipListIterator的*操作符
  if (!current)
    throw std::runtime_error("Dereferencing invalid iterator");
  return {current->key_, current->value_};
}

IteratorType SkipListIterator::get_type() const {
  // TODO: Lab1.2 任务：实现SkipListIterator的get_type
  // ? 主要是为了熟悉基类的定义和继承关系
  return IteratorType::SkipListIterator;
}

bool SkipListIterator::is_valid() const {
  return current && !current->key_.empty();
}
bool SkipListIterator::is_end() const { return current == nullptr; }

std::string SkipListIterator::get_key() const { return current->key_; }
std::string SkipListIterator::get_value() const { return current->value_; }
uint64_t SkipListIterator::get_tranc_id() const { return current->tranc_id_; }

// ************************ SkipList ************************
// 构造函数
SkipList::SkipList(int max_lvl) : max_level(max_lvl), current_level(1) {
  head = std::make_shared<SkipListNode>("", "", max_level, 0);
  dis_01 = std::uniform_int_distribution<>(0, 1);
  dis_level = std::uniform_int_distribution<>(0, (1 << max_lvl) - 1);
  gen = std::mt19937(std::random_device()());
}

int SkipList::random_level() {
  // ? 通过"抛硬币"的方式随机生成层数：
  // ? - 每次有50%的概率增加一层
  // ? - 确保层数分布为：第1层100%，第2层50%，第3层25%，以此类推
  // ? - 层数范围限制在[1, max_level]之间，避免浪费内存
  for (int i = 1; i <= max_level; i++) {
    if (dis_01(gen) == 1) {
      return i;
    }
  }
  return max_level;
}

// 插入或更新键值对
void SkipList::put(const std::string &key, const std::string &value,
                   uint64_t tranc_id) {
  spdlog::trace("SkipList--put({}, {}, {})", key, value, tranc_id);

  // TODO: Lab1.1  任务：实现插入或更新键值对
  // ? Hint: 你需要保证不同`Level`的步长从底层到高层逐渐增加
  // ? 你可能需要使用到`random_level`函数以确定层数, 其注释中为你提供一种思路
  // ? tranc_id 为事务id, 现在你不需要关注它, 直接将其传递到 SkipListNode
  // 的构造函数中即可
  std::vector<std::shared_ptr<SkipListNode>> update(max_level, nullptr);
  auto curr = head;
  for (int i = current_level - 1; i >= 0; i--) {
    while (curr->forward_[i] && curr->forward_[i]->key_ < key) {
      curr = curr->forward_[i];
    }
    update[i] = curr;
  }

  // For transactional support, we always insert a new node.
  // The `get` method will find the correct version.
  int node_level = random_level();
  if (node_level > max_level)
    node_level = max_level;
  if (node_level > current_level) {
    for (int i = current_level; i < node_level; ++i) {
      update[i] = head;
    }
    current_level = node_level;
  }
  std::shared_ptr<SkipListNode> node =
      std::make_shared<SkipListNode>(key, value, node_level, tranc_id);
  for (int i = 0; i < node_level; i++) {
    node->forward_[i] = update[i]->forward_[i];
    if (node->forward_[i]) {
      node->forward_[i]->backward_[i] = node;
    }
    update[i]->forward_[i] = node;
    node->backward_[i] = update[i];
  }
  size_bytes += key.size() + value.size() + sizeof(uint64_t);
}

// 查找键值对
SkipListIterator SkipList::get(const std::string &key, uint64_t tranc_id) {
  // spdlog::trace("SkipList--get({}) called", key);
  // ? 你可以参照上面的注释完成日志输出以便于调试
  // ? 日志为输出到你执行二进制所在目录下的log文件夹

  // TODO: Lab1.1 任务：实现查找键值对,
  // TODO: 并且你后续需要额外实现SkipListIterator中的TODO部分(Lab1.2)
  auto curr = head;
  for (int i = current_level - 1; i >= 0; i--) {
    while (curr->forward_[i] and curr->forward_[i]->key_ < key) {
      curr = curr->forward_[i];
    }
  }
  curr = curr->forward_[0];
  // Find node with matching key and valid transaction ID
  std::shared_ptr<SkipListNode> best_match = nullptr;
  while (curr != nullptr && curr->key_ == key) {
    if (tranc_id == 0 || curr->tranc_id_ <= tranc_id) {
      if (best_match == nullptr || curr->tranc_id_ > best_match->tranc_id_) {
        best_match = curr;
      }
    }
    curr = curr->forward_[0];
  }
  if (best_match != nullptr) {
    return SkipListIterator(best_match);
  } else {
    return SkipListIterator{};
  }
}

// 删除键值对
// ! 这里的 remove 是跳表本身真实的 remove,  lsm 应该使用 put 空值表示删除,
// ! 这里只是为了实现完整的 SkipList 不会真正被上层调用
void SkipList::remove(const std::string &key) {
  std::vector<std::shared_ptr<SkipListNode>> update(max_level, nullptr);
  auto curr = head;
  for (int i = current_level - 1; i >= 0; i--) {
    while (curr->forward_[i] && curr->forward_[i]->key_ < key) {
      curr = curr->forward_[i];
    }
    update[i] = curr;
  }

  // Start from the first node that could match the key
  curr = curr->forward_[0];

  // Remove all nodes that match the key
  while (curr != nullptr && curr->key_ == key) {
    auto node_to_remove = curr;
    size_bytes -= node_to_remove->key_.size() + node_to_remove->value_.size() +
                  sizeof(uint64_t);

    // Update forward and backward pointers for all levels of the node
    for (int i = 0; i < node_to_remove->forward_.size(); ++i) {
      if (update[i]->forward_[i] == node_to_remove) {
        update[i]->forward_[i] = node_to_remove->forward_[i];
        if (node_to_remove->forward_[i]) {
          node_to_remove->forward_[i]->backward_[i] = update[i];
        }
      }
    }
    curr = curr->forward_[0];
  }

  // Optionally decrease current_level if highest levels are empty
  while (current_level > 1 && head->forward_[current_level - 1] == nullptr) {
    current_level--;
  }
}

// 刷盘时可以直接遍历最底层链表
std::vector<std::tuple<std::string, std::string, uint64_t>> SkipList::flush() {
  // std::shared_lock<std::shared_mutex> slock(rw_mutex);
  spdlog::debug("SkipList--flush(): Starting to flush skiplist data");

  std::vector<std::tuple<std::string, std::string, uint64_t>> data;
  auto node = head->forward_[0];
  while (node) {
    data.emplace_back(node->key_, node->value_, node->tranc_id_);
    node = node->forward_[0];
  }

  spdlog::debug("SkipList--flush(): Flushed {} entries", data.size());

  return data;
}

size_t SkipList::get_size() {
  // std::shared_lock<std::shared_mutex> slock(rw_mutex);
  return size_bytes;
}

// 清空跳表，释放内存
void SkipList::clear() {
  // std::unique_lock<std::shared_mutex> lock(rw_mutex);
  head = std::make_shared<SkipListNode>("", "", max_level, 0);
  size_bytes = 0;
}

SkipListIterator SkipList::begin() {
  // return SkipListIterator(head->forward[0], rw_mutex);
  return SkipListIterator(head->forward_[0]);
}

SkipListIterator SkipList::end() {
  return SkipListIterator(); // 使用空构造函数
}

// 找到前缀的起始位置
// 返回第一个前缀匹配或者大于前缀的迭代器
SkipListIterator SkipList::begin_preffix(const std::string &preffix) {
  // TODO: Lab1.3 任务：实现前缀查询的起始位置
  auto curr = head;
  for (int i = current_level - 1; i >= 0; i--) {
    while (curr->forward_[i] && curr->forward_[i]->key_ < preffix) {
      curr = curr->forward_[i];
    }
  }
  curr = curr->forward_[0];

  // Find first node that starts with prefix or is greater than prefix
  while (curr && curr->key_ < preffix) {
    curr = curr->forward_[0];
  }

  return SkipListIterator(curr);
}

// 找到前缀的终结位置
SkipListIterator SkipList::end_preffix(const std::string &prefix) {
  // TODO: Lab1.3 任务：实现前缀查询的终结位置
  auto curr = head;
  for (int i = current_level - 1; i >= 0; i--) {
    while (curr->forward_[i] && curr->forward_[i]->key_ < prefix) {
      curr = curr->forward_[i];
    }
  }
  curr = curr->forward_[0];

  // Find first node that doesn't start with prefix
  while (curr && curr->key_.substr(0, prefix.size()) == prefix) {
    curr = curr->forward_[0];
  }

  return SkipListIterator(curr);
}

// ? 这里单调谓词的含义是, 整个数据库只会有一段连续区间满足此谓词
// ? 例如之前特化的前缀查询，以及后续可能的范围查询，都可以转化为谓词查询
// ? 返回第一个满足谓词的位置和最后一个满足谓词的迭代器
// ? 如果不存在, 范围nullptr
// ? 谓词作用于key, 且保证满足谓词的结果只在一段连续的区间内, 例如前缀匹配的谓词
// ? predicate返回值:
// ?   0: 满足谓词
// ?   >0: 不满足谓词, 需要向右移动
// ?   <0: 不满足谓词, 需要向左移动
// ! Skiplist 中的谓词查询不会进行事务id的判断, 需要上层自己进行判断
std::optional<std::pair<SkipListIterator, SkipListIterator>>
SkipList::iters_monotony_predicate(
    std::function<int(const std::string &)> predicate) {
  // TODO: Lab1.3 任务：实现谓词查询的起始位置
  auto curr = head->forward_[0];
  std::shared_ptr<SkipListNode> start_node = nullptr;
  std::shared_ptr<SkipListNode> end_node = nullptr;

  // Find first node that satisfies predicate
  while (curr) {
    if (predicate(curr->key_) == 0) {
      start_node = curr;
      break;
    } else if (predicate(curr->key_) > 0) {
      curr = curr->forward_[0];
    } else {
      break;
    }
  }

  if (!start_node) {
    return std::nullopt;
  }

  // Find first node after start that doesn't satisfy predicate
  curr = start_node->forward_[0];
  while (curr && predicate(curr->key_) == 0) {
    curr = curr->forward_[0];
  }
  end_node = curr;

  return std::make_pair(SkipListIterator(start_node),
                        SkipListIterator(end_node));
}

// ? 打印跳表, 你可以在出错时调用此函数进行调试
void SkipList::print_skiplist() {
  for (int level = 0; level < current_level; level++) {
    std::cout << "Level " << level << ": ";
    auto current = head->forward_[level];
    while (current) {
      std::cout << current->key_;
      current = current->forward_[level];
      if (current) {
        std::cout << " -> ";
      }
    }
    std::cout << std::endl;
  }
  std::cout << std::endl;
}
} // namespace tiny_lsm