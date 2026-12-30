/* Copyright (c) 2021 OceanBase and/or its affiliates. All rights reserved.
miniob is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
         http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "sql/stmt/update_stmt.h"

#include "common/log/log.h"
#include "sql/stmt/filter_stmt.h"
#include "storage/db/db.h"
#include "storage/field/field_meta.h"
#include "storage/table/table.h"

UpdateStmt::UpdateStmt(
    Table *table, const FieldMeta *field, const Value &value, FilterStmt *filter_stmt)
    : table_(table), field_(field), value_(value), filter_stmt_(filter_stmt)
{}

UpdateStmt::~UpdateStmt()
{
  delete filter_stmt_;
  filter_stmt_ = nullptr;
}

RC UpdateStmt::create(Db *db, const UpdateSqlNode &update_sql, Stmt *&stmt)
{
  stmt = nullptr;

  if (db == nullptr) {
    LOG_WARN("invalid argument. db is null");
    return RC::INVALID_ARGUMENT;
  }

  const char *table_name = update_sql.relation_name.c_str();

  Table *table = db->find_table(table_name);
  if (table == nullptr) {
    LOG_WARN("no such table. table_name=%s", table_name);
    return RC::SCHEMA_TABLE_NOT_EXIST;
  }

  // 检查要更新的字段是否存在
  const FieldMeta *field = table->table_meta().field(update_sql.attribute_name.c_str());
  if (field == nullptr) {
    LOG_WARN("no such field. table_name=%s, field_name=%s",
        table_name, update_sql.attribute_name.c_str());
    return RC::SCHEMA_FIELD_NOT_EXIST;
  }

  // 将新值转换为目标字段的数据类型
  Value new_value;
  RC rc = Value::cast_to(update_sql.value, field->type(), new_value);
  if (rc != RC::SUCCESS) {
    LOG_WARN("failed to cast update value. field_name=%s, rc=%s",
        field->name(), strrc(rc));
    return rc;
  }

  // 构建 WHERE 条件
  unordered_map<string, Table *> table_map;
  table_map.insert(pair<string, Table *>(string(table_name), table));

  FilterStmt *filter_stmt = nullptr;
  rc = FilterStmt::create(db, table, &table_map,
      update_sql.conditions.data(),
      static_cast<int>(update_sql.conditions.size()),
      filter_stmt);

  if (rc != RC::SUCCESS) {
    LOG_WARN("failed to create update filter. rc=%s", strrc(rc));
    delete filter_stmt;
    return rc;
  }

  stmt = new UpdateStmt(table, field, new_value, filter_stmt);
  return RC::SUCCESS;
}
