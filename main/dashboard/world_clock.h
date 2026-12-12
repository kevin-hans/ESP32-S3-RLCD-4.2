// 声明世界时钟：预设城市、夏令时规则和本地时间换算，纯逻辑（不依赖系统时区）。
#pragma once

#include "i18n.h"

#include <stdint.h>

enum class DstRule : uint8_t { kNone, kUs, kEu, kAu };

struct WorldCity {
    uint8_t id;
    Str name;
    int16_t std_offset_min; // 标准时间相对 UTC 的分钟数
    DstRule dst;
};

struct WorldLocalTime {
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;
    int weekday = 0;          // 0=周日
    int day_diff = 0;         // 相对参照时区的日期差：-1 昨天 / 0 同一天 / +1 明天
    bool dst_active = false;
    int offset_min = 0;       // 当前实际偏移（含夏令时）
};

inline constexpr int kWorldClockSlots = 3;

int world_city_count();
const WorldCity *world_city_by_id(int id);
// 默认三城：东京、伦敦、纽约。
void world_clock_default_ids(uint8_t out[kWorldClockSlots]);
// 校验一组城市 id（每个都存在且互不重复）。
bool world_clock_ids_valid(const uint8_t ids[kWorldClockSlots]);

// 某个 UTC 时刻在该城市的偏移（分钟，含夏令时）。
int world_city_offset_min(const WorldCity &city, int64_t utc_epoch, bool *dst_active);
// 换算城市本地时间；ref_offset_min 是设备自己的时区偏移，用来判断“昨天/明天”。
WorldLocalTime world_city_local_time(const WorldCity &city, int64_t utc_epoch, int ref_offset_min);

// 按名称找城市：中文名、日文名、英文名都可（忽略大小写，子串匹配）。找不到返回 -1。
int world_city_find_by_name(const char *name);
