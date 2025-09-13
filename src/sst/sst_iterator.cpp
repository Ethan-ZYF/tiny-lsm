#include "../../include/sst/sst_iterator.h"
#include <cstddef>
#include <optional>
#include <stdexcept>
#include "../../include/sst/sst.h"

namespace tiny_lsm {

// predicate返回值:
//   0: 满足谓词
//   >0: 不满足谓词, 需要向右移动
//   <0: 不满足谓词, 需要向左移动
//
// sst_iters_monotony_predicate 用于在 SST 文件中查找满足谓词的区间迭代器。
// 返回值为 (begin, end) 区间，表示所有满足谓词的元素。
//
// 参数:
//   sst: SST 文件对象
//   tranc_id: 事务ID, 用于可见性判断
//   predicate: 单调谓词函数, 对 key 进行判断
std::optional<std::pair<SstIterator, SstIterator>> sst_iters_monotony_predicate(
    std::shared_ptr<SST> sst, uint64_t tranc_id, std::function<int(const std::string&)> predicate) {
  // TODO: Lab 3.7 实现谓词查询功能
  // 最终区间的 begin/end 迭代器
  std::optional<SstIterator> final_begin = std::nullopt;
  std::optional<SstIterator> final_end = std::nullopt;
  // 遍历所有 block
  for (int block_idx = 0; block_idx < sst->meta_entries.size(); block_idx++) {
    auto block = sst->read_block(block_idx);

    BlockMeta& meta_i = sst->meta_entries[block_idx];
    // 如果当前 block 的 key 区间不满足谓词, 可以提前终止
    if (predicate(meta_i.first_key) < 0 || predicate(meta_i.last_key) > 0) {
      break;
    }

    // 在 block 内查找满足谓词的区间
    auto result_i = block->get_monotony_predicate_iters(tranc_id, predicate);
    if (result_i.has_value()) {
      auto [i_begin, i_end] = result_i.value();
      // 第一次找到 begin
      if (!final_begin.has_value()) {
        auto tmp_it = SstIterator(sst, tranc_id);
        tmp_it.set_block_idx(block_idx);
        tmp_it.set_block_it(i_begin);
        final_begin = tmp_it;
      }
      // 每次都更新 end
      auto tmp_it = SstIterator(sst, tranc_id);
      tmp_it.set_block_idx(block_idx);
      tmp_it.set_block_it(i_end);
      // 如果已经到达 SST 末尾, 置为 end
      if (tmp_it.is_end() && tmp_it.m_block_idx == sst->num_blocks()) {
        tmp_it.set_block_it(nullptr);
      }
      final_end = tmp_it;
    }
  }
  // 没有找到满足谓词的区间
  if (!final_begin.has_value() || !final_end.has_value()) {
    return std::nullopt;
  }
  return std::make_pair(final_begin.value(), final_end.value());
}

// 构造函数: 定位到第一个 key
SstIterator::SstIterator(std::shared_ptr<SST> sst, uint64_t tranc_id)
    : m_sst(sst), m_block_idx(0), m_block_it(nullptr), max_tranc_id_(tranc_id) {
  if (m_sst) {
    seek_first();
  }
}

// 构造函数: 定位到指定 key
SstIterator::SstIterator(std::shared_ptr<SST> sst, const std::string& key, uint64_t tranc_id)
    : m_sst(sst), m_block_idx(0), m_block_it(nullptr), max_tranc_id_(tranc_id) {
  if (m_sst) {
    seek(key);
  }
}

// 设置当前 block 的索引
void SstIterator::set_block_idx(size_t idx) {
  m_block_idx = idx;
}
// 设置当前 block 的迭代器
void SstIterator::set_block_it(std::shared_ptr<BlockIterator> it) {
  m_block_it = it;
}

// 定位到 SST 的第一个 key
void SstIterator::seek_first() {
  // TODO: Lab 3.6 将迭代器定位到第一个key
  if (m_sst == nullptr || m_sst->num_blocks() == 0) {
    m_block_it = nullptr;
    return;
  }
  auto block = m_sst->read_block(0);
  if (block == nullptr) {
    m_block_it = nullptr;
    return;
  }
  m_block_it = std::make_shared<BlockIterator>(block, 0, max_tranc_id_);
}

// 定位到指定 key
void SstIterator::seek(const std::string& key) {
  // TODO: Lab 3.6 将迭代器定位到指定key的位置
  if (!m_sst) {
    m_block_it = nullptr;
    return;
  }

  try {
    // 查找 key 所在的 block
    m_block_idx = m_sst->find_block_idx(key);
    if (m_block_idx == -1 || m_block_idx >= m_sst->num_blocks()) {
      // 置为 end
      // TODO: 这个边界情况需要添加单元测试
      m_block_it = nullptr;
      m_block_idx = m_sst->num_blocks();
      return;
    }
    auto block = m_sst->read_block(m_block_idx);
    if (!block) {
      m_block_it = nullptr;
      return;
    }
    // 在 block 内定位到 key
    m_block_it = std::make_shared<BlockIterator>(block, key, max_tranc_id_);
    if (m_block_it->is_end()) {
      // block 中找不到
      m_block_idx = m_sst->num_blocks();
      m_block_it = nullptr;
      return;
    }
  } catch (const std::exception&) {
    m_block_it = nullptr;
    return;
  }
}

// 获取当前迭代器指向的 key
std::string SstIterator::key() {
  if (!m_block_it) {
    throw std::runtime_error("Iterator is invalid");
  }
  return (*m_block_it)->first;
}

// 获取当前迭代器指向的 value
std::string SstIterator::value() {
  if (!m_block_it) {
    throw std::runtime_error("Iterator is invalid");
  }
  return (*m_block_it)->second;
}

// 迭代器自增: 移动到下一个元素
BaseIterator& SstIterator::operator++() {
  // TODO: Lab 3.6 实现迭代器自增
  if (!m_block_it) {  // 添加空指针检查
    return *this;
  }
  ++(*m_block_it);
  // 如果当前 block 结束, 跳到下一个 block
  if (m_block_it->is_end()) {
    m_block_idx++;
    if (m_block_idx < m_sst->num_blocks()) {
      // 读取下一个block
      auto next_block = m_sst->read_block(m_block_idx);
      BlockIterator new_blk_it(next_block, 0, max_tranc_id_);
      (*m_block_it) = new_blk_it;
    } else {
      // 没有下一个block, 置为 end
      m_block_it = nullptr;
    }
  }
  return *this;
}

// 比较两个迭代器是否相等
bool SstIterator::operator==(const BaseIterator& other) const {
  if (other.get_type() != IteratorType::SstIterator) {
    return false;
  }
  auto other2 = dynamic_cast<const SstIterator&>(other);
  // 比较 SST 对象和 block 索引
  if (m_sst != other2.m_sst || m_block_idx != other2.m_block_idx) {
    return false;
  }

  // 都为 end
  if (!m_block_it && !other2.m_block_it) {
    return true;
  }

  // 一个为 end, 一个不为 end
  if (!m_block_it || !other2.m_block_it) {
    return false;
  }

  // 比较 block 内部迭代器
  return *m_block_it == *other2.m_block_it;
}

// 比较两个迭代器是否不相等
bool SstIterator::operator!=(const BaseIterator& other) const {
  // TODO: Lab 3.6 实现迭代器比较
  return !(*this == other);
}

// 迭代器解引用: 获取当前元素
SstIterator::value_type SstIterator::operator*() const {
  // TODO: Lab 3.6 实现迭代器解引用
  if (!m_block_it) {
    throw std::runtime_error("Iterator is invalid");
  }
  return (**m_block_it);
}

// 获取迭代器类型
IteratorType SstIterator::get_type() const {
  return IteratorType::SstIterator;
}

// 获取当前事务ID
uint64_t SstIterator::get_tranc_id() const {
  return max_tranc_id_;
}
// 判断迭代器是否为 end
bool SstIterator::is_end() const {
  return !m_block_it;
}

// 判断迭代器是否有效
bool SstIterator::is_valid() const {
  return m_block_it && !m_block_it->is_end() && m_block_idx < m_sst->num_blocks();
}
// 获取当前元素的指针
SstIterator::pointer SstIterator::operator->() const {
  update_current();
  return &(*cached_value);
}

// 更新当前缓存的元素
void SstIterator::update_current() const {
  if (!cached_value && m_block_it && !m_block_it->is_end()) {
    cached_value = *(*m_block_it);
  }
}

// 合并多个 SST 迭代器, 返回堆迭代器区间
std::pair<HeapIterator, HeapIterator> SstIterator::merge_sst_iterator(std::vector<SstIterator> iter_vec,
                                                                      uint64_t tranc_id) {
  if (iter_vec.empty()) {
    return std::make_pair(HeapIterator(), HeapIterator());
  }

  HeapIterator it_begin;
  for (auto& iter : iter_vec) {
    while (iter.is_valid() && !iter.is_end()) {
      // 将每个元素插入堆迭代器
      it_begin.items.emplace(iter.key(), iter.value(), -iter.m_sst->get_sst_id(), 0,
                             tranc_id);  // ! 此处的level暂时没有作用, 都作用于同一层的比较
      ++iter;
    }
  }
  return std::make_pair(it_begin, HeapIterator());
}
}  // namespace tiny_lsm