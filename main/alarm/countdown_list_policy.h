// 声明倒计时列表的纯逻辑：最多 4 个并行、按单调时钟计时，不受 NTP 校时或手动改时间影响。
#pragma once

#include "alarm_model.h"

#include <stddef.h>
#include <stdint.h>

inline constexpr int kCountdownMaxCount = 4;
inline constexpr uint32_t kCountdownMaxSeconds = 7U * 24U * 60U * 60U;

struct CountdownEntry {
    uint8_t id;           // 1..255，与闹钟 id 各自独立编号
    int64_t deadline_us;  // 单调时钟微秒（esp_timer_get_time）
    uint32_t total_ms;
    char label[kAlarmLabelLen];
};

struct CountdownList {
    uint8_t count;
    uint8_t next_id;
    CountdownEntry entries[kCountdownMaxCount];
};

enum class CountdownAddStatus {
    kAdded,
    kListFull,
    kInvalid,
};

struct CountdownAddResult {
    CountdownAddStatus status = CountdownAddStatus::kInvalid;
    uint8_t id = 0;
};

void countdown_list_init(CountdownList *list);
CountdownAddResult countdown_list_add(CountdownList *list,
                                      int64_t now_us,
                                      uint32_t duration_seconds,
                                      const char *label);
bool countdown_list_cancel(CountdownList *list, uint8_t id);
void countdown_list_clear(CountdownList *list);
// 取出所有已到期的条目（从列表中移除），按到期先后排序。返回取出的个数。
int countdown_list_take_expired(CountdownList *list,
                                int64_t now_us,
                                CountdownEntry *out,
                                size_t capacity);
// 距离最近一个到期的毫秒数；没有倒计时返回 -1；已到期返回 0。
int64_t countdown_list_next_wait_ms(const CountdownList &list, int64_t now_us);
uint32_t countdown_remaining_ms(const CountdownEntry &entry, int64_t now_us);
const CountdownEntry *countdown_list_find(const CountdownList &list, uint8_t id);
