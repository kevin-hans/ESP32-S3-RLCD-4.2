// 定义多闹钟的数据模型：条目、列表容量、星期掩码和本地时钟分钟戳。纯数据，不依赖硬件。
#pragma once

#include <stddef.h>
#include <stdint.h>

inline constexpr int kAlarmMaxCount = 16;
// 含结尾 NUL；按 UTF-8 截断，48 字节约可放 16 个汉字。
inline constexpr size_t kAlarmLabelLen = 48;
// 星期掩码：bit0=周日 … bit6=周六，与 struct tm::tm_wday 一致；0 表示只响一次。
inline constexpr uint8_t kAlarmWeekdayOnce = 0;
inline constexpr uint8_t kAlarmWeekdayAll = 0x7F;
inline constexpr uint8_t kAlarmWeekdayWorkdays = 0x3E; // 周一到周五
inline constexpr uint8_t kAlarmWeekdayWeekend = 0x41;  // 周六、周日
// 超过计划时刻多久仍视为“到点”，用于其他提示音占用期间的延迟触发。
inline constexpr int32_t kAlarmGraceMinutes = 2;
inline constexpr int32_t kAlarmStampNever = INT32_MIN;

struct AlarmEntry {
    uint8_t id;           // 1..255，创建后保持不变，用于语音按编号删除
    bool enabled;
    uint8_t hour;
    uint8_t minute;
    uint8_t weekday_mask; // 0 = 单次
    char label[kAlarmLabelLen];
    // 仅运行时使用，不持久化：最近一次已处理的计划分钟戳，防止同一分钟重复触发。
    int32_t fired_stamp;
};

struct AlarmList {
    uint8_t count;
    uint8_t next_id;
    AlarmEntry entries[kAlarmMaxCount];
};

// 本地墙上时钟的拆分；day_number 是自 1970-01-01 起的本地天数。
struct AlarmLocalClock {
    int32_t day_number;
    uint8_t weekday;      // 0=周日
    uint16_t minute_of_day;
    uint8_t second;
    uint16_t millisecond;
};

static_assert(kAlarmMaxCount > 0 && kAlarmMaxCount <= 255, "alarm ids are one byte");
static_assert(kAlarmWeekdayAll == 0x7F, "weekday mask covers exactly seven days");
static_assert((kAlarmWeekdayWorkdays | kAlarmWeekdayWeekend) == kAlarmWeekdayAll,
              "workdays and weekend must partition the week");
static_assert((kAlarmWeekdayWorkdays & kAlarmWeekdayWeekend) == 0,
              "workdays and weekend must not overlap");
