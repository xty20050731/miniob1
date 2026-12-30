
/* Copyright (c) 2021 OceanBase and/or its affiliates. All rights reserved.
miniob is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
         http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "sql/operator/update_physical_operator.h"

#include "common/log/log.h"
#include "storage/field/field_meta.h"
#include "storage/table/table.h"
#include "storage/trx/trx.h"

RC UpdatePhysicalOperator::open(Trx *trx)
{
  if (children_.empty()) {
    return RC::SUCCESS;
  }

  if (trx == nullptr || table_ == nullptr || field_ == nullptr) {
    return RC::INVALID_ARGUMENT;
  }

  unique_ptr<PhysicalOperator> &child = children_[0];

  RC rc = child->open(trx);
  if (rc != RC::SUCCESS) {
    LOG_WARN("failed to open child operator: %s", strrc(rc));
    return rc;
  }

  trx_ = trx;

  vector<Record> records;

  // 先收集符合条件的记录，避免扫描过程中修改记录
  while (OB_SUCC(rc = child->next())) {
    Tuple *tuple = child->current_tuple();
    if (tuple == nullptr) {
      LOG_WARN("failed to get current tuple");
      child->close();
      return RC::INTERNAL;
    }

   RowTuple *row_tuple = static_cast<RowTuple *>(tuple);
Record &record = row_tuple->record();

// 深拷贝记录，避免关闭扫描算子后原记录失效
records.emplace_back();
Record &copied_record = records.back();

rc = copied_record.copy_data(record.data(), record.len());
if (rc != RC::SUCCESS) {
  LOG_WARN("failed to copy scanned record: %s", strrc(rc));
  child->close();
  return rc;
}

copied_record.set_rid(record.rid());
copied_record.set_key(record.key());
  }

  child->close();

  if (rc != RC::RECORD_EOF) {
    LOG_WARN("failed to scan records: %s", strrc(rc));
    return rc;
  }

  // 逐条生成新记录并更新
  for (Record &old_record : records) {
    Record new_record;

    rc = new_record.copy_data(old_record.data(), old_record.len());
    if (rc != RC::SUCCESS) {
      LOG_WARN("failed to copy record: %s", strrc(rc));
      return rc;
    }

    new_record.set_rid(old_record.rid());
    new_record.set_key(old_record.key());

    // 计算需要复制的字段长度
    int copy_len = field_->len();
    int data_len = value_.length();

    if (field_->type() == AttrType::CHARS && copy_len > data_len) {
      copy_len = data_len + 1;
    }

    rc = new_record.set_field(
        field_->offset(), copy_len, value_.data());

    if (rc != RC::SUCCESS) {
      LOG_WARN("failed to set updated field: %s", strrc(rc));
      return rc;
    }

    rc = trx_->update_record(table_, old_record, new_record);
    if (rc != RC::SUCCESS) {
      LOG_WARN("failed to update record: %s", strrc(rc));
      return rc;
    }
  }

  return RC::SUCCESS;
}

RC UpdatePhysicalOperator::next()
{
  return RC::RECORD_EOF;
}

RC UpdatePhysicalOperator::close()
{
  return RC::SUCCESS;
}
