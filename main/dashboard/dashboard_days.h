// 声明倒数日（距某个日期还有几天）：数据模型、排序和 NVS blob 编解码，纯逻辑。
#pragma once

#include <stddef.h>
#include <stdint.h>

inline constexpr int kDaysMaxItems = 8;
inline constexpr size_t kDaysNameMaxChars = 8;
inline constexpr size_t kDaysNameMaxBytes = kDaysNameMaxChars * 3;
inline constexpr uint8_t kDaysCodecVersion = 1;
inline constexpr size_t kDaysCodecMaxBytes = 2 + kDaysMaxItems * (4 + 1 + kDaysNameMaxBytes);

struct DaysItem {
    char name[kDaysNameMaxBytes + 1] = {};
    uint32_t date = 0; // yyyymmdd
};

struct DaysList {
    int count = 0;
    DaysItem items[kDaysMaxItems] = {};
};

enum class DaysAddStatus { kOk, kInvalidName, kBadDate, kFull, kDuplicate };

bool days_name_valid(const char *name);
// 同名同日期视为重复；同名不同日期会更新日期（例如把生日改了）。
DaysAddStatus days_add(DaysList *list, const char *name, uint32_t date);
bool days_remove(DaysList *list, int index);
int days_find(const DaysList &list, const char *needle);
// 删除早于 today 的项（已过去的日子不再倒数），返回删除数。
int days_purge_past(DaysList *list, uint32_t today);
// 还有几天（0 = 今天，负数 = 已过）；日期非法返回 INT32_MIN。
int32_t days_remaining(const DaysItem &item, uint32_t today);
// 按剩余天数升序给出下标，过去的项排除。返回条数。
int days_sorted_indices(const DaysList &list, uint32_t today, int out[kDaysMaxItems]);

size_t days_encode(const DaysList &list, uint8_t *out, size_t capacity);
bool days_decode(const uint8_t *data, size_t length, DaysList *out);
