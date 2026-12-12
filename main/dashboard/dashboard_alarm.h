// 声明看板需要的“下一个闹钟”计算和倒计时标签压缩，纯逻辑。
#pragma once

#include "alarm_model.h"
#include "countdown_list_policy.h"

#include <stddef.h>
#include <stdint.h>

struct DashNextAlarm {
    bool valid = false;
    int hour = 0;
    int minute = 0;
    int day_offset = 0;      // 0=今天 1=明天 …
    int weekday = 0;         // 目标日的星期，0=周日
    int minutes_until = 0;   // 距离触发的分钟数（当前分钟内为 0）
    char label[kAlarmLabelLen] = {};
};

// 在已启用的闹钟里找最早触发的一个。weekday: 0=周日；minute_of_day: 0..1439。
// 单次闹钟只算今天（它在响过或错过后会被运行时停用，所以这里不跨日猜测）。
DashNextAlarm dashboard_find_next_alarm(const AlarmList &list, int weekday, int minute_of_day);

// 把标签截成最多 max_chars 个字符（芯片里只放得下 3 个字）。
void dashboard_short_label(const char *label, size_t max_chars, char *out, size_t out_len);
// 倒计时剩余秒数 -> "m:ss"（不足 1 小时）或 "h:mm:ss"。
void dashboard_format_clock(int64_t seconds, char *out, size_t out_len);

// 即将到来的提醒（闹钟下一次触发 + 运行中的倒计时），按剩余时间升序。
struct DashUpcoming {
    bool valid = false;
    bool is_countdown = false;
    int hour = 0;
    int minute = 0;
    int day_offset = 0;
    int weekday = 0;
    int64_t seconds_until = 0;
    char label[kAlarmLabelLen] = {};
};

// 返回写入 out 的条数（<= max_items）。倒计时需要单调时钟 now_us，已到点的不算。
int dashboard_upcoming(const AlarmList &alarms,
                       const CountdownList &countdowns,
                       int64_t now_us,
                       int weekday,
                       int minute_of_day,
                       DashUpcoming *out,
                       int max_items);
