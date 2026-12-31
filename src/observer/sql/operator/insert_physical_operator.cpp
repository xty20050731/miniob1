
/* Copyright (c) 2021 OceanBase and/or its affiliates. All rights reserved.
miniob is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
         http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

//
// Created by WangYunlai on 2021/6/9.
//

#include "sql/operator/insert_physical_operator.h"
#include "sql/stmt/insert_stmt.h"
#include "storage/table/table.h"
#include "storage/trx/trx.h"

using namespace std;

InsertPhysicalOperator::InsertPhysicalOperator(Table *table, vector<vector<Value>> &&values)
    : table_(table), values_(std::move(values))
{}

RC InsertPhysicalOperator::open(Trx *trx)
{
  if (table_ == nullptr || trx == nullptr) {
    return RC::INVALID_ARGUMENT;
  }

  // 第一阶段：先构造所有记录，确保数据类型、字段数量等检查全部通过。
  vector<Record> records;
  records.reserve(values_.size());

  for (const vector<Value> &values : values_) {
    Record record;
    RC rc = table_->make_record(static_cast<int>(values.size()), values.data(), record);
    if (rc != RC::SUCCESS) {
      LOG_WARN("failed to make record. rc=%s", strrc(rc));
      return rc;
    }

    records.emplace_back(std::move(record));
  }

  // 第二阶段：逐条插入，并保存已经成功插入的记录。
  vector<Record> inserted_records;
  inserted_records.reserve(records.size());

  for (Record &record : records) {
    RC rc = trx->insert_record(table_, record);
    if (rc != RC::SUCCESS) {
      LOG_WARN("failed to insert record. rc=%s, start rollback", strrc(rc));

      // 插入失败时，撤销本次语句中此前已经成功插入的记录。
      for (auto iter = inserted_records.rbegin(); iter != inserted_records.rend(); ++iter) {
        RC rollback_rc = table_->delete_record(*iter);
        if (rollback_rc != RC::SUCCESS) {
          LOG_ERROR("failed to rollback inserted record. rc=%s", strrc(rollback_rc));
        }
      }

      return rc;
    }

    // Record 的复制构造函数会深拷贝其拥有的数据，并保留 RID。
    inserted_records.emplace_back(record);
  }

  return RC::SUCCESS;
}

RC InsertPhysicalOperator::next()
{
  return RC::RECORD_EOF;
}

RC InsertPhysicalOperator::close()
{
  return RC::SUCCESS;
}
