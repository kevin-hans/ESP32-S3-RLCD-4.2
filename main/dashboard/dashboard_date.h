// 声明看板使用的纯公历日期工具（不依赖系统时区和 libc 时间函数）。
#pragma once

#include <stdint.h>

// 公历日期，用 yyyymmdd 整数表示，0 表示“没有日期”。
struct CivilDate {
    int year = 0;
    int month = 0;
    int day = 0;
};

inline constexpr uint32_t kNoDate = 0;

bool civil_date_valid(int year, int month, int day);
uint32_t civil_date_pack(int year, int month, int day);
bool civil_date_unpack(uint32_t packed, CivilDate *out);
// 1970-01-01 起的天数，可为负。
int32_t civil_days_from_date(int year, int month, int day);
CivilDate civil_date_from_days(int32_t days);
// 0=周日 … 6=周六。
int civil_weekday(int year, int month, int day);
// b 比 a 晚几天（负数表示更早）。任一日期非法返回 INT32_MIN。
int32_t civil_days_between(uint32_t a, uint32_t b);

// 解析用户说的日期：2026-12-25 / 2026/12/25 / 20261225 / 12-25 / 12/25（缺年份时取今年，已过则明年）。
// 失败返回 kNoDate。today 为 yyyymmdd。
uint32_t civil_parse_date(const char *text, uint32_t today);
