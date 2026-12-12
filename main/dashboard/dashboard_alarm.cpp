// 实现下一个闹钟计算和倒计时文本压缩。
#include "dashboard_alarm.h"

#include "dashboard_text.h"

#include <stdio.h>
#include <string.h>

namespace {
// 单个闹钟下一次触发的信息；不会触发（停用/非法/没有任何重复日）时返回 valid=false。
DashNextAlarm next_occurrence(const AlarmEntry &e, int weekday, int minute_of_day)
{
    DashNextAlarm out;
    if (!e.enabled || e.hour > 23 || e.minute > 59) {
        return out;
    }
    const int at = e.hour * 60 + e.minute;
    int offset = -1;
    if (e.weekday_mask == kAlarmWeekdayOnce) {
        // 单次闹钟响一次后自行关闭，所以只要它还启用，就是“下一次出现”：今天没过就今天，过了就明天。
        offset = at >= minute_of_day ? 0 : 1;
    } else {
        for (int d = 0; d <= 7; ++d) {
            const int wd = (weekday + d) % 7;
            if ((e.weekday_mask & (1 << wd)) && (d > 0 || at >= minute_of_day)) {
                offset = d;
                break;
            }
        }
    }
    if (offset < 0) {
        return out;
    }
    out.valid = true;
    out.hour = e.hour;
    out.minute = e.minute;
    out.day_offset = offset;
    out.weekday = (weekday + offset) % 7;
    out.minutes_until = offset * 1440 + at - minute_of_day;
    strlcpy(out.label, e.label, sizeof(out.label));
    return out;
}
} // namespace

DashNextAlarm dashboard_find_next_alarm(const AlarmList &list, int weekday, int minute_of_day)
{
    DashNextAlarm best;
    if (weekday < 0 || weekday > 6 || minute_of_day < 0 || minute_of_day >= 1440) {
        return best;
    }
    for (int i = 0; i < list.count && i < kAlarmMaxCount; ++i) {
        const DashNextAlarm candidate = next_occurrence(list.entries[i], weekday, minute_of_day);
        if (candidate.valid && (!best.valid || candidate.minutes_until < best.minutes_until)) {
            best = candidate;
        }
    }
    return best;
}

int dashboard_upcoming(const AlarmList &alarms,
                       const CountdownList &countdowns,
                       int64_t now_us,
                       int weekday,
                       int minute_of_day,
                       DashUpcoming *out,
                       int max_items)
{
    if (!out || max_items <= 0 || weekday < 0 || weekday > 6 || minute_of_day < 0 || minute_of_day >= 1440) {
        return 0;
    }
    int n = 0;
    DashUpcoming all[kAlarmMaxCount + kCountdownMaxCount];
    int total = 0;
    for (int i = 0; i < alarms.count && i < kAlarmMaxCount; ++i) {
        const DashNextAlarm a = next_occurrence(alarms.entries[i], weekday, minute_of_day);
        if (!a.valid) {
            continue;
        }
        DashUpcoming item;
        item.valid = true;
        item.is_countdown = false;
        item.hour = a.hour;
        item.minute = a.minute;
        item.day_offset = a.day_offset;
        item.weekday = a.weekday;
        item.seconds_until = static_cast<int64_t>(a.minutes_until) * 60;
        strlcpy(item.label, a.label, sizeof(item.label));
        all[total++] = item;
    }
    for (int i = 0; i < countdowns.count && i < kCountdownMaxCount; ++i) {
        const int64_t remaining_ms = countdown_remaining_ms(countdowns.entries[i], now_us);
        if (remaining_ms <= 0) {
            continue;
        }
        DashUpcoming item;
        item.valid = true;
        item.is_countdown = true;
        item.seconds_until = (remaining_ms + 999) / 1000;
        strlcpy(item.label, countdowns.entries[i].label, sizeof(item.label));
        all[total++] = item;
    }
    // 插入排序（总数不超过 20）。
    for (int i = 1; i < total; ++i) {
        const DashUpcoming key = all[i];
        int j = i - 1;
        while (j >= 0 && all[j].seconds_until > key.seconds_until) {
            all[j + 1] = all[j];
            --j;
        }
        all[j + 1] = key;
    }
    for (; n < total && n < max_items; ++n) {
        out[n] = all[n];
    }
    return n;
}

void dashboard_short_label(const char *label, size_t max_chars, char *out, size_t out_len)
{
    if (!out || out_len == 0) {
        return;
    }
    dashboard_trim_copy(out, out_len, label ? label : "");
    dashboard_truncate_chars(out, max_chars);
}

void dashboard_format_clock(int64_t seconds, char *out, size_t out_len)
{
    if (!out || out_len == 0) {
        return;
    }
    if (seconds < 0) {
        seconds = 0;
    }
    if (seconds >= 3600) {
        snprintf(out, out_len, "%d:%02d:%02d", static_cast<int>(seconds / 3600), static_cast<int>(seconds % 3600 / 60),
                 static_cast<int>(seconds % 60));
    } else {
        snprintf(out, out_len, "%d:%02d", static_cast<int>(seconds / 60), static_cast<int>(seconds % 60));
    }
}
