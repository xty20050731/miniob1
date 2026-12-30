
#include "common/type/date_type.h"

#include <cstdio>
#include <cstdint>
#include <cstring>
#include "common/log/log.h"
#include "common/value.h"
#include "storage/common/column.h"

namespace {

bool is_leap_year(int year)
{
  return (year % 400 == 0) || (year % 4 == 0 && year % 100 != 0);
}

int days_in_month(int year, int month)
{
  static const int days[] = {
      31, 28, 31, 30, 31, 30,
      31, 31, 30, 31, 30, 31
  };

  if (month < 1 || month > 12) {
    return 0;
  }

  if (month == 2 && is_leap_year(year)) {
    return 29;
  }

  return days[month - 1];
}

// 将年月日转换成从 1970-01-01 开始的天数
int date_to_days(int year, int month, int day)
{
  int days = 0;

  for (int y = 1970; y < year; y++) {
    days += is_leap_year(y) ? 366 : 365;
  }

  for (int m = 1; m < month; m++) {
    days += days_in_month(year, m);
  }

  return days + day - 1;
}

// 将天数转换回年月日
void days_to_date(int days, int &year, int &month, int &day)
{
  year = 1970;

  while (true) {
    int year_days = is_leap_year(year) ? 366 : 365;
    if (days < year_days) {
      break;
    }
    days -= year_days;
    year++;
  }

  month = 1;

  while (true) {
    int month_days = days_in_month(year, month);
    if (days < month_days) {
      break;
    }
    days -= month_days;
    month++;
  }

  day = days + 1;
}


bool parse_date(const string &data, int &days)
{
  int year = 0;
  int month = 0;
  int day = 0;

  if (data.size() < 8 || data.size() > 10) {
    return false;
  }

  size_t first_dash = data.find('-');
  if (first_dash != 4) {
    return false;
  }

  size_t second_dash = data.find('-', first_dash + 1);
  if (second_dash == string::npos ||
      data.find('-', second_dash + 1) != string::npos) {
    return false;
  }

  string year_str = data.substr(0, first_dash);
  string month_str = data.substr(first_dash + 1, second_dash - first_dash - 1);
  string day_str = data.substr(second_dash + 1);

  if (year_str.size() != 4 ||
      month_str.empty() || month_str.size() > 2 ||
      day_str.empty() || day_str.size() > 2) {
    return false;
  }

  for (char c : data) {
    if (c != '-' && (c < '0' || c > '9')) {
      return false;
    }
  }

  if (sscanf(data.c_str(), "%d-%d-%d", &year, &month, &day) != 3) {
    return false;
  }

  if (year < 1970 || year > 2038) {
    return false;
  }

  if (month < 1 || month > 12) {
    return false;
  }

  if (day < 1 || day > days_in_month(year, month)) {
    return false;
  }

  if (year == 2038 && (month > 2 || (month == 2 && day > 28))) {
    return false;
  }

  days = date_to_days(year, month, day);
  return true;
}


} // namespace
int DateType::compare(const Value &left, const Value &right) const
{
  int left_value = left.get_int();
  int right_value = right.get_int();

  if (left_value < right_value) {
    return -1;
  }
  if (left_value > right_value) {
    return 1;
  }
  return 0;
}
int DateType::compare(
    const Column &left, const Column &right, int left_idx, int right_idx) const
{
  int32_t left_value = ((int32_t *)left.data())[left_idx];
  int32_t right_value = ((int32_t *)right.data())[right_idx];

  if (left_value < right_value) {
    return -1;
  }
  if (left_value > right_value) {
    return 1;
  }
  return 0;
}



RC DateType::cast_to(const Value &val, AttrType type, Value &result) const
{
  if (type == AttrType::DATES) {
    result.set_date(val.get_int());
    return RC::SUCCESS;
  }

  return RC::SCHEMA_FIELD_TYPE_MISMATCH;
}

int DateType::cast_cost(AttrType type)
{
  if (type == AttrType::DATES) {
    return 0;
  }

  return INT32_MAX;
}

RC DateType::set_value_from_str(Value &val, const string &data) const
{
  int days = 0;

  if (!parse_date(data, days)) {
    LOG_WARN("invalid date value: %s", data.c_str());
    return RC::INVALID_ARGUMENT;
  }

  val.set_date(days);
  return RC::SUCCESS;
}

RC DateType::to_string(const Value &val, string &result) const
{
  int year = 0;
  int month = 0;
  int day = 0;

  days_to_date(val.get_int(), year, month, day);

  char buffer[16];
  snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d", year, month, day);
  result = buffer;

  return RC::SUCCESS;
}
