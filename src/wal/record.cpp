// src/wal/record.cpp

#include "../../include/wal/record.h"
#include <cstddef>
#include <cstring>

namespace tiny_lsm {

Record Record::createRecord(uint64_t tranc_id) {
  // TODO: Lab 5.3 实现创建事务的Record
  Record record;
  record.tranc_id_ = tranc_id;
  record.operation_type_ = OperationType::CREATE;
  return record;
}
Record Record::commitRecord(uint64_t tranc_id) {
  // TODO: Lab 5.3 实现提交事务的Record
  Record record;
  record.tranc_id_ = tranc_id;
  record.operation_type_ = OperationType::COMMIT;
  return record;
}
Record Record::rollbackRecord(uint64_t tranc_id) {
  // TODO: Lab 5.3 实现回滚事务的Record
  Record record;
  record.tranc_id_ = tranc_id;
  record.operation_type_ = OperationType::ROLLBACK;
  return record;
}
Record Record::putRecord(uint64_t tranc_id, const std::string& key, const std::string& value) {
  // TODO: Lab 5.3 实现插入键值对的Record
  Record record;
  record.tranc_id_ = tranc_id;
  record.operation_type_ = OperationType::PUT;
  record.key_ = key;
  record.value_ = value;
  return record;
}
Record Record::deleteRecord(uint64_t tranc_id, const std::string& key) {
  // TODO: Lab 5.3 实现删除键值对的Record
  Record record;
  record.tranc_id_ = tranc_id;
  record.operation_type_ = OperationType::DELETE;
  record.key_ = key;
  return record;
}

std::vector<uint8_t> Record::encode() const {
  // TODO: Lab 5.3 实现Record的编码函数
  std::vector<uint8_t> data;
  data.push_back(static_cast<uint8_t>(operation_type_));
  data.push_back(static_cast<uint8_t>(tranc_id_ >> 56));
  data.push_back(static_cast<uint8_t>(tranc_id_ >> 48));
  data.push_back(static_cast<uint8_t>(tranc_id_ >> 40));
  data.push_back(static_cast<uint8_t>(tranc_id_ >> 32));
  data.push_back(static_cast<uint8_t>(tranc_id_ >> 24));
  data.push_back(static_cast<uint8_t>(tranc_id_ >> 16));
  data.push_back(static_cast<uint8_t>(tranc_id_ >> 8));
  data.push_back(static_cast<uint8_t>(tranc_id_));

  // Encode key and value for PUT and DELETE operations
  if (operation_type_ == OperationType::PUT || operation_type_ == OperationType::DELETE) {
    // Encode key length and key data
    uint32_t key_len = key_.size();
    data.push_back(static_cast<uint8_t>(key_len >> 24));
    data.push_back(static_cast<uint8_t>(key_len >> 16));
    data.push_back(static_cast<uint8_t>(key_len >> 8));
    data.push_back(static_cast<uint8_t>(key_len));
    for (char c : key_) {
      data.push_back(static_cast<uint8_t>(c));
    }

    // Encode value for PUT operations
    if (operation_type_ == OperationType::PUT) {
      uint32_t value_len = value_.size();
      data.push_back(static_cast<uint8_t>(value_len >> 24));
      data.push_back(static_cast<uint8_t>(value_len >> 16));
      data.push_back(static_cast<uint8_t>(value_len >> 8));
      data.push_back(static_cast<uint8_t>(value_len));
      for (char c : value_) {
        data.push_back(static_cast<uint8_t>(c));
      }
    }
  }

  return data;
}

std::vector<Record> Record::decode(const std::vector<uint8_t>& data) {
  // TODO: Lab 5.3 实现Record的解码函数
  std::vector<Record> records;
  size_t i = 0;
  while (i + 8 < data.size()) {
    Record record;
    record.operation_type_ = static_cast<OperationType>(data[i]);
    record.tranc_id_ = (static_cast<uint64_t>(data[i + 1]) << 56) | (static_cast<uint64_t>(data[i + 2]) << 48) |
                       (static_cast<uint64_t>(data[i + 3]) << 40) | (static_cast<uint64_t>(data[i + 4]) << 32) |
                       (static_cast<uint64_t>(data[i + 5]) << 24) | (static_cast<uint64_t>(data[i + 6]) << 16) |
                       (static_cast<uint64_t>(data[i + 7]) << 8) | (static_cast<uint64_t>(data[i + 8]));
    i += 9;

    // Decode key and value for PUT and DELETE operations
    if (record.operation_type_ == OperationType::PUT || record.operation_type_ == OperationType::DELETE) {
      if (i + 3 < data.size()) {
        // Decode key length and key data
        uint32_t key_len = (static_cast<uint32_t>(data[i]) << 24) | (static_cast<uint32_t>(data[i + 1]) << 16) |
                           (static_cast<uint32_t>(data[i + 2]) << 8) | (static_cast<uint32_t>(data[i + 3]));
        i += 4;

        if (i + key_len <= data.size()) {
          record.key_.assign(reinterpret_cast<const char*>(&data[i]), key_len);
          i += key_len;

          // Decode value for PUT operations
          if (record.operation_type_ == OperationType::PUT) {
            if (i + 3 < data.size()) {
              uint32_t value_len = (static_cast<uint32_t>(data[i]) << 24) | (static_cast<uint32_t>(data[i + 1]) << 16) |
                                   (static_cast<uint32_t>(data[i + 2]) << 8) | (static_cast<uint32_t>(data[i + 3]));
              i += 4;

              if (i + value_len <= data.size()) {
                record.value_.assign(reinterpret_cast<const char*>(&data[i]), value_len);
                i += value_len;
              }
            }
          }
        }
      }
    }

    records.push_back(record);
  }
  return records;
}
void Record::print() const {
  std::cout << "Record: tranc_id=" << tranc_id_ << ", operation_type=" << static_cast<int>(operation_type_)
            << ", key=" << key_ << ", value=" << value_ << std::endl;
}

bool Record::operator==(const Record& other) const {
  if (tranc_id_ != other.tranc_id_ || operation_type_ != other.operation_type_) {
    return false;
  }

  // 不需要 key 和 value 比较的情况
  if (operation_type_ == OperationType::CREATE || operation_type_ == OperationType::COMMIT ||
      operation_type_ == OperationType::ROLLBACK) {
    return true;
  }

  // 需要 key 比较的情况
  if (operation_type_ == OperationType::DELETE) {
    return key_ == other.key_;
  }

  // 需要 key 和 value 比较的情况
  return key_ == other.key_ && value_ == other.value_;
}

bool Record::operator!=(const Record& other) const {
  return !(*this == other);
}
}  // namespace tiny_lsm