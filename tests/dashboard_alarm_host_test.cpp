// 校验下一个闹钟计算和倒计时文本。
#include "dashboard_alarm.h"

#include <assert.h>
#include <string.h>

namespace {
AlarmList make_list()
{
    AlarmList l = {};
    return l;
}

void add(AlarmList *l, int h, int m, uint8_t mask, const char *label, bool enabled = true)
{
    AlarmEntry &e = l->entries[l->count++];
    e = {};
    e.id = l->count;
    e.enabled = enabled;
    e.hour = h;
    e.minute = m;
    e.weekday_mask = mask;
    strlcpy(e.label, label, sizeof(e.label));
}

void test_next()
{
    AlarmList l = make_list();
    assert(!dashboard_find_next_alarm(l, 6, 600).valid);
    add(&l, 23, 0, kAlarmWeekdayAll, "睡觉");
    add(&l, 7, 30, kAlarmWeekdayAll, "吃药");
    add(&l, 18, 0, kAlarmWeekdayOnce, "洗衣", false); // 停用的忽略
    // 周六 11:18：最近的是今晚 23:00（吃药在明早）。
    DashNextAlarm n = dashboard_find_next_alarm(l, 6, 11 * 60 + 18);
    assert(n.valid && n.hour == 23 && n.minute == 0 && n.day_offset == 0 && n.minutes_until == 11 * 60 + 42);
    assert(strcmp(n.label, "睡觉") == 0 && n.weekday == 6);
    // 23:30：下一个是明早 07:30。
    n = dashboard_find_next_alarm(l, 6, 23 * 60 + 30);
    assert(n.hour == 7 && n.day_offset == 1 && n.weekday == 0 && n.minutes_until == 8 * 60);
    // 恰好在当前分钟：算 0 分钟后。
    n = dashboard_find_next_alarm(l, 6, 23 * 60);
    assert(n.hour == 23 && n.minutes_until == 0);
    // 工作日闹钟在周五晚上之后顺延到周一。
    AlarmList w = make_list();
    add(&w, 9, 0, kAlarmWeekdayWorkdays, "开会");
    n = dashboard_find_next_alarm(w, 5, 20 * 60); // 周五 20:00
    assert(n.day_offset == 3 && n.weekday == 1 && n.minutes_until == 3 * 1440 + 9 * 60 - 20 * 60);
    n = dashboard_find_next_alarm(w, 6, 10 * 60); // 周六
    assert(n.day_offset == 2 && n.weekday == 1);
    n = dashboard_find_next_alarm(w, 1, 8 * 60); // 周一 08:00 当天还没到
    assert(n.day_offset == 0 && n.minutes_until == 60);
    n = dashboard_find_next_alarm(w, 1, 9 * 60 + 1); // 周一已过，下一次是周二
    assert(n.day_offset == 1 && n.weekday == 2);
    // 单次闹钟：今天没过就今天响，已过就明天响（响一次后才会关闭）。
    AlarmList o = make_list();
    add(&o, 8, 0, kAlarmWeekdayOnce, "单次");
    n = dashboard_find_next_alarm(o, 3, 9 * 60);
    assert(n.valid && n.day_offset == 1 && n.weekday == 4 && n.minutes_until == 1440 - 60);
    assert(dashboard_find_next_alarm(o, 3, 7 * 60).minutes_until == 60);
    // 只有周日的闹钟：周日当天已过 -> 7 天后。
    AlarmList s = make_list();
    add(&s, 8, 0, 0x01, "周日");
    n = dashboard_find_next_alarm(s, 0, 9 * 60);
    assert(n.day_offset == 7 && n.minutes_until == 7 * 1440 - 60);
    // 非法输入。
    assert(!dashboard_find_next_alarm(l, 7, 0).valid && !dashboard_find_next_alarm(l, 0, 1440).valid &&
           !dashboard_find_next_alarm(l, -1, 0).valid);
    AlarmList bad = make_list();
    add(&bad, 25, 0, kAlarmWeekdayAll, "坏");
    assert(!dashboard_find_next_alarm(bad, 0, 0).valid);
}

void test_text()
{
    char out[32];
    dashboard_short_label("泡茶很久很久", 3, out, sizeof(out));
    assert(strcmp(out, "泡茶很") == 0);
    dashboard_short_label("  ab  ", 3, out, sizeof(out));
    assert(strcmp(out, "ab") == 0);
    dashboard_short_label(nullptr, 3, out, sizeof(out));
    assert(out[0] == '\0');
    dashboard_format_clock(252, out, sizeof(out));
    assert(strcmp(out, "4:12") == 0);
    dashboard_format_clock(48, out, sizeof(out));
    assert(strcmp(out, "0:48") == 0);
    dashboard_format_clock(3600 + 61, out, sizeof(out));
    assert(strcmp(out, "1:01:01") == 0);
    dashboard_format_clock(-5, out, sizeof(out));
    assert(strcmp(out, "0:00") == 0);
    dashboard_format_clock(5, out, 3); // 缓冲太小不越界
    assert(strlen(out) <= 2);
}
void test_upcoming()
{
    AlarmList l = make_list();
    add(&l, 23, 0, kAlarmWeekdayAll, "睡觉");
    add(&l, 7, 30, kAlarmWeekdayAll, "吃药");
    add(&l, 9, 0, kAlarmWeekdayOnce, "单次已过", true);
    add(&l, 12, 0, kAlarmWeekdayAll, "停用", false);
    CountdownList c = {};
    c.count = 2;
    c.entries[0].deadline_us = 1000 + 18LL * 60 * 1000000;
    strlcpy(c.entries[0].label, "洗衣机", sizeof(c.entries[0].label));
    c.entries[1].deadline_us = 500; // 已到点
    strlcpy(c.entries[1].label, "过期", sizeof(c.entries[1].label));
    c.entries[0].total_ms = c.entries[1].total_ms = 1000;
    DashUpcoming out[4];
    // 周六 10:00，单调时钟 now=1000us。
    int n = dashboard_upcoming(l, c, 1000, 6, 10 * 60, out, 4);
    assert(n == 4); // 单次 09:00 已过今天，算明天那一次
    assert(out[0].is_countdown && strcmp(out[0].label, "洗衣机") == 0 && out[0].seconds_until == 18 * 60);
    assert(!out[1].is_countdown && out[1].hour == 23 && out[1].day_offset == 0);
    assert(out[2].hour == 7 && out[2].day_offset == 1 && out[2].seconds_until == (21 * 60 + 30) * 60);
    assert(out[3].hour == 9 && out[3].day_offset == 1 && out[3].seconds_until == 23 * 3600);
    // 容量限制：只取最早的 2 条。
    n = dashboard_upcoming(l, c, 1000, 6, 10 * 60, out, 2);
    assert(n == 2 && out[0].is_countdown && out[1].hour == 23);
    // 空输入和非法参数。
    AlarmList empty = make_list();
    CountdownList none = {};
    assert(dashboard_upcoming(empty, none, 0, 0, 0, out, 4) == 0);
    assert(dashboard_upcoming(l, c, 0, 9, 0, out, 4) == 0 && dashboard_upcoming(l, c, 0, 0, 0, nullptr, 4) == 0 &&
           dashboard_upcoming(l, c, 0, 0, 0, out, 0) == 0);
}
} // namespace

int main()
{
    test_next();
    test_text();
    test_upcoming();
    return 0;
}
