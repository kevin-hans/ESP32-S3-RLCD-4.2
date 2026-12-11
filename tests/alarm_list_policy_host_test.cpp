// 验证多闹钟列表的增删、重复规则、到点判断、午夜跨天、防重复触发和下次等待计算。
#include "alarm_list_policy.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <string>

namespace {

// 2026-12-11 是周五；day_number=20798，weekday=5。
constexpr int32_t kFriday = 20798;

AlarmLocalClock clk(int32_t day, int weekday, int hour, int minute, int second = 0, int ms = 0)
{
    AlarmLocalClock clock = {};
    clock.day_number = day;
    clock.weekday = static_cast<uint8_t>(weekday);
    clock.minute_of_day = static_cast<uint16_t>(hour * 60 + minute);
    clock.second = static_cast<uint8_t>(second);
    clock.millisecond = static_cast<uint16_t>(ms);
    return clock;
}

int32_t stamp_of(const AlarmLocalClock &clock)
{
    return alarm_clock_stamp(clock);
}

AlarmList make_list()
{
    AlarmList list;
    alarm_list_init(&list);
    return list;
}

bool valid_utf8(const char *text)
{
    const unsigned char *p = reinterpret_cast<const unsigned char *>(text);
    while (*p) {
        int extra = 0;
        if (*p < 0x80) {
            extra = 0;
        } else if ((*p & 0xE0) == 0xC0) {
            extra = 1;
        } else if ((*p & 0xF0) == 0xE0) {
            extra = 2;
        } else if ((*p & 0xF8) == 0xF0) {
            extra = 3;
        } else {
            return false;
        }
        ++p;
        for (int i = 0; i < extra; ++i, ++p) {
            if ((*p & 0xC0) != 0x80) {
                return false;
            }
        }
    }
    return true;
}

void test_clock_conversion()
{
    struct tm local = {};
    local.tm_year = 70;
    local.tm_mon = 0;
    local.tm_mday = 1;
    local.tm_wday = 4;
    assert(alarm_clock_from_tm(local, 0).day_number == 0);

    local.tm_year = 2024 - 1900;
    local.tm_mon = 1;
    local.tm_mday = 29; // 闰日
    local.tm_wday = 4;
    assert(alarm_clock_from_tm(local, 0).day_number == 19782);

    local.tm_year = 2026 - 1900;
    local.tm_mon = 11;
    local.tm_mday = 11;
    local.tm_wday = 5;
    local.tm_hour = 7;
    local.tm_min = 30;
    local.tm_sec = 15;
    const AlarmLocalClock c = alarm_clock_from_tm(local, 250);
    assert(c.day_number == kFriday && c.weekday == 5);
    assert(c.minute_of_day == 7 * 60 + 30 && c.second == 15 && c.millisecond == 250);

    // 跨年：12-31 与 01-01 相邻。
    local.tm_mday = 31;
    const int32_t dec31 = alarm_clock_from_tm(local, 0).day_number;
    local.tm_year = 2027 - 1900;
    local.tm_mon = 0;
    local.tm_mday = 1;
    assert(alarm_clock_from_tm(local, 0).day_number == dec31 + 1);
    // 负的毫秒（时间源异常）归零，不能产生越界字段。
    assert(alarm_clock_from_tm(local, -5).millisecond == 0);
}

void test_label_sanitize()
{
    char out[kAlarmLabelLen];
    assert(alarm_label_sanitize("  开会  ", out, sizeof(out)) == strlen("开会"));
    assert(strcmp(out, "开会") == 0);
    alarm_label_sanitize("a\nb\tc", out, sizeof(out));
    assert(strcmp(out, "a b c") == 0);
    alarm_label_sanitize("\n\t  \r", out, sizeof(out));
    assert(out[0] == '\0');
    assert(alarm_label_sanitize(nullptr, out, sizeof(out)) == 0 && out[0] == '\0');
    assert(alarm_label_sanitize("x", nullptr, 8) == 0);
    assert(alarm_label_sanitize("x", out, 0) == 0);

    // 任何容量下，输出都必须是完整 UTF-8，且是原文的前缀。
    const char *text = "吃药提醒abc饭后半小时";
    for (size_t cap = 1; cap <= 40; ++cap) {
        char small[48];
        memset(small, 0x7f, sizeof(small));
        const size_t len = alarm_label_sanitize(text, small, cap);
        assert(len < cap);
        assert(small[len] == '\0');
        assert(strlen(small) == len);
        assert(valid_utf8(small));
        assert(strncmp(small, text, len) == 0);
    }
    // 结尾空白在截断后也要去掉。
    char tail[8];
    alarm_label_sanitize("ab   cdef", tail, 6);
    assert(strcmp(tail, "ab") == 0);
}

void test_repeat_text()
{
    char text[32];
    alarm_repeat_text(kAlarmWeekdayOnce, text, sizeof(text));
    assert(strcmp(text, "单次") == 0);
    alarm_repeat_text(kAlarmWeekdayAll, text, sizeof(text));
    assert(strcmp(text, "每天") == 0);
    alarm_repeat_text(kAlarmWeekdayWorkdays, text, sizeof(text));
    assert(strcmp(text, "工作日") == 0);
    alarm_repeat_text(kAlarmWeekdayWeekend, text, sizeof(text));
    assert(strcmp(text, "周末") == 0);
    // 周一、三、五 = bit1|bit3|bit5
    alarm_repeat_text((1U << 1) | (1U << 3) | (1U << 5), text, sizeof(text));
    assert(strcmp(text, "周一三五") == 0);
    // 周日排在最后。
    alarm_repeat_text((1U << 0) | (1U << 2), text, sizeof(text));
    assert(strcmp(text, "周二日") == 0);
    // 容量过小：不能越界，也不能留下半个汉字。
    for (size_t cap = 1; cap <= 12; ++cap) {
        char tiny[16];
        memset(tiny, 0x7f, sizeof(tiny));
        alarm_repeat_text((1U << 1) | (1U << 3) | (1U << 5), tiny, cap);
        assert(strlen(tiny) < cap);
        assert(valid_utf8(tiny));
    }
}

void test_weekday_rules()
{
    assert(alarm_weekday_mask_valid(0));
    assert(alarm_weekday_mask_valid(0x7F));
    assert(!alarm_weekday_mask_valid(0x80));
    assert(!alarm_weekday_mask_valid(0xFF));
    assert(alarm_weekday_allows(kAlarmWeekdayOnce, 3)); // 单次不限星期
    assert(alarm_weekday_allows(kAlarmWeekdayWorkdays, 1));
    assert(!alarm_weekday_allows(kAlarmWeekdayWorkdays, 0));
    assert(!alarm_weekday_allows(kAlarmWeekdayWorkdays, 6));
    assert(alarm_weekday_allows(kAlarmWeekdayWeekend, 0));
    assert(!alarm_weekday_allows(kAlarmWeekdayAll, 7)); // 非法星期
    assert(!alarm_weekday_allows(kAlarmWeekdayAll, -1));
    assert(alarm_time_fields_valid(0, 0) && alarm_time_fields_valid(23, 59));
    assert(!alarm_time_fields_valid(24, 0) && !alarm_time_fields_valid(0, 60));
    assert(!alarm_time_fields_valid(-1, 0) && !alarm_time_fields_valid(0, -1));
}

void test_add_and_ordering()
{
    AlarmList list = make_list();
    AlarmAddResult a = alarm_list_add(&list, 8, 30, kAlarmWeekdayOnce, "晚点", 0);
    AlarmAddResult b = alarm_list_add(&list, 7, 0, kAlarmWeekdayWorkdays, "上班", 0);
    AlarmAddResult c = alarm_list_add(&list, 7, 0, kAlarmWeekdayOnce, "", 0);
    assert(a.status == AlarmAddStatus::kAdded && b.status == AlarmAddStatus::kAdded &&
           c.status == AlarmAddStatus::kAdded);
    assert(a.id != b.id && b.id != c.id && a.id != c.id);
    assert(list.count == 3);
    // 按 (时间, id) 排序：7:00 的两条在前，同时间按 id。
    assert(list.entries[0].hour == 7 && list.entries[1].hour == 7 && list.entries[2].hour == 8);
    assert(list.entries[0].id < list.entries[1].id);
    assert(list.entries[2].id == a.id);
    assert(strcmp(alarm_list_find(list, b.id)->label, "上班") == 0);

    // 完全相同的 (时间, 规则) 不新增，只更新 label 并重新启用。
    alarm_list_set_enabled(&list, b.id, false, 0);
    AlarmAddResult again = alarm_list_add(&list, 7, 0, kAlarmWeekdayWorkdays, "新标签", 5);
    assert(again.status == AlarmAddStatus::kUpdatedExisting && again.id == b.id);
    assert(list.count == 3);
    assert(alarm_list_find(list, b.id)->enabled);
    assert(strcmp(alarm_list_find(list, b.id)->label, "新标签") == 0);
    assert(alarm_list_find(list, b.id)->fired_stamp == 5);
    // 不带 label 时保留旧 label。
    alarm_list_add(&list, 7, 0, kAlarmWeekdayWorkdays, "", 6);
    assert(strcmp(alarm_list_find(list, b.id)->label, "新标签") == 0);

    // 非法输入。
    assert(alarm_list_add(&list, 24, 0, 0, "", 0).status == AlarmAddStatus::kInvalid);
    assert(alarm_list_add(&list, 0, 60, 0, "", 0).status == AlarmAddStatus::kInvalid);
    assert(alarm_list_add(&list, 1, 1, 0x80, "", 0).status == AlarmAddStatus::kInvalid);
    assert(alarm_list_add(nullptr, 1, 1, 0, "", 0).status == AlarmAddStatus::kInvalid);
    assert(list.count == 3);

    // 过长 label 被截断且仍是合法 UTF-8。
    std::string long_label;
    for (int i = 0; i < 40; ++i) {
        long_label += "汉";
    }
    AlarmAddResult d = alarm_list_add(&list, 9, 0, kAlarmWeekdayOnce, long_label.c_str(), 0);
    assert(d.status == AlarmAddStatus::kAdded);
    const AlarmEntry *entry = alarm_list_find(list, d.id);
    assert(strlen(entry->label) < kAlarmLabelLen && valid_utf8(entry->label));
}

void test_full_list_and_stale_replacement()
{
    AlarmList list = make_list();
    for (int i = 0; i < kAlarmMaxCount; ++i) {
        // 全部是周期闹钟，彼此时间不同。
        assert(alarm_list_add(&list, i, 0, kAlarmWeekdayAll, "", 0).status == AlarmAddStatus::kAdded);
    }
    assert(list.count == kAlarmMaxCount);
    assert(alarm_list_add(&list, 20, 5, kAlarmWeekdayAll, "", 0).status == AlarmAddStatus::kListFull);
    // 已满时重复下达已有条目仍然成功（只是更新），不应被“满”拒绝。
    assert(alarm_list_add(&list, 3, 0, kAlarmWeekdayAll, "x", 0).status ==
           AlarmAddStatus::kUpdatedExisting);

    // 一个已响过的单次闹钟（disabled + once）可以被回收。
    AlarmList once_list = make_list();
    for (int i = 0; i < kAlarmMaxCount; ++i) {
        alarm_list_add(&once_list, i, 0, kAlarmWeekdayOnce, "", 0);
    }
    const uint8_t stale_id = once_list.entries[4].id;
    once_list.entries[4].enabled = false;
    // 启用着的单次闹钟不能被回收。
    AlarmList protected_list = once_list;
    protected_list.entries[4].enabled = true;
    assert(alarm_list_add(&protected_list, 22, 0, kAlarmWeekdayOnce, "", 0).status ==
           AlarmAddStatus::kListFull);
    AlarmAddResult replaced = alarm_list_add(&once_list, 22, 0, kAlarmWeekdayOnce, "新", 0);
    assert(replaced.status == AlarmAddStatus::kReplacedStale);
    assert(once_list.count == kAlarmMaxCount);
    assert(alarm_list_find(once_list, stale_id) == nullptr);
    assert(alarm_list_find(once_list, replaced.id) != nullptr);
    // 已停用的周期闹钟不是“已响过的单次”，不可回收。
    AlarmList repeat_list = make_list();
    for (int i = 0; i < kAlarmMaxCount; ++i) {
        alarm_list_add(&repeat_list, i, 0, kAlarmWeekdayAll, "", 0);
    }
    repeat_list.entries[0].enabled = false;
    assert(alarm_list_add(&repeat_list, 22, 0, kAlarmWeekdayAll, "", 0).status ==
           AlarmAddStatus::kListFull);
}

void test_ids_are_unique_and_wrap()
{
    AlarmList list = make_list();
    list.next_id = 254;
    bool seen[256] = {};
    for (int round = 0; round < 40; ++round) {
        AlarmAddResult r = alarm_list_add(&list, round % 24, round % 60, kAlarmWeekdayAll, "", 0);
        assert(r.status == AlarmAddStatus::kAdded);
        assert(r.id != 0);
        // 同时存在的 id 不得重复。
        int hits = 0;
        for (int i = 0; i < list.count; ++i) {
            hits += list.entries[i].id == r.id;
        }
        assert(hits == 1);
        seen[r.id] = true;
        if (list.count == kAlarmMaxCount) {
            alarm_list_remove(&list, list.entries[0].id);
        }
    }
    assert(seen[254] && seen[255] && seen[1]); // 越过 255 回到 1，且从不分配 0
    assert(!seen[0]);
}

void test_remove_enable_clear()
{
    AlarmList list = make_list();
    const uint8_t a = alarm_list_add(&list, 7, 0, 0, "", 0).id;
    const uint8_t b = alarm_list_add(&list, 8, 0, 0, "", 0).id;
    const uint8_t c = alarm_list_add(&list, 9, 0, 0, "", 0).id;
    assert(alarm_list_enabled_count(list) == 3);
    assert(alarm_list_set_enabled(&list, b, false, 0));
    assert(alarm_list_enabled_count(list) == 2);
    assert(!alarm_list_set_enabled(&list, 200, true, 0));

    // 重新启用会重新上膛。
    assert(alarm_list_set_enabled(&list, b, true, 777));
    assert(alarm_list_find(list, b)->fired_stamp == 777);
    // 本来就启用时再次启用，不应改写 fired_stamp。
    alarm_list_find(list, b);
    list.entries[1].fired_stamp = 5;
    assert(alarm_list_set_enabled(&list, b, true, 999));
    assert(list.entries[1].fired_stamp == 5);

    assert(alarm_list_remove(&list, b));
    assert(list.count == 2 && alarm_list_find(list, b) == nullptr);
    assert(list.entries[0].id == a && list.entries[1].id == c);
    assert(!alarm_list_remove(&list, b));
    assert(!alarm_list_remove(nullptr, a));
    // 被移除的槽位清零，不留旧数据。
    assert(list.entries[2].id == 0 && list.entries[2].label[0] == '\0');

    const uint8_t next = list.next_id;
    alarm_list_clear(&list);
    assert(list.count == 0 && alarm_list_enabled_count(list) == 0);
    // 清空后继续单调分配，不会立刻复用旧 id 让语音误删。
    assert(list.next_id == next);
}

AlarmEntry make_entry(int hour, int minute, uint8_t mask, int32_t fired)
{
    AlarmEntry entry = {};
    entry.id = 1;
    entry.enabled = true;
    entry.hour = static_cast<uint8_t>(hour);
    entry.minute = static_cast<uint8_t>(minute);
    entry.weekday_mask = mask;
    entry.fired_stamp = fired;
    return entry;
}

void test_due_basic_and_grace()
{
    const AlarmLocalClock armed_time = clk(kFriday, 5, 6, 0);
    const int32_t armed = stamp_of(armed_time);
    AlarmEntry once = make_entry(7, 0, kAlarmWeekdayOnce, armed);

    assert(!alarm_entry_due(once, clk(kFriday, 5, 6, 59, 59)));
    assert(alarm_entry_due(once, clk(kFriday, 5, 7, 0)));
    assert(alarm_entry_due(once, clk(kFriday, 5, 7, 0, 59, 999)));
    // 宽限期内（其他提示音占用时延迟）仍算到点。
    assert(alarm_entry_due(once, clk(kFriday, 5, 7, 2)));
    assert(!alarm_entry_due(once, clk(kFriday, 5, 7, 3)));

    // 已停用或尚未上膛的条目不触发。
    AlarmEntry disabled = once;
    disabled.enabled = false;
    assert(!alarm_entry_due(disabled, clk(kFriday, 5, 7, 0)));
    AlarmEntry unarmed = once;
    unarmed.fired_stamp = kAlarmStampNever;
    assert(!alarm_entry_due(unarmed, clk(kFriday, 5, 7, 0)));
}

void test_due_not_refired_and_late_set()
{
    // 在 7:01 才设置“7:00 单次”：创建时 fired=当前分钟，不能立刻补响。
    const AlarmLocalClock late = clk(kFriday, 5, 7, 1);
    AlarmEntry created_late = make_entry(7, 0, kAlarmWeekdayOnce, stamp_of(late));
    assert(!alarm_entry_due(created_late, late));
    assert(!alarm_entry_due(created_late, clk(kFriday, 5, 7, 2)));
    // 第二天 7:00 才会响（单次闹钟在 7:01 设置，下一次是明天）。
    assert(alarm_entry_due(created_late, clk(kFriday + 1, 6, 7, 0)));

    // 响过一次之后不会在同一分钟再响。
    AlarmEntry repeat = make_entry(7, 0, kAlarmWeekdayAll, stamp_of(clk(kFriday, 5, 6, 0)));
    assert(alarm_entry_due(repeat, clk(kFriday, 5, 7, 0)));
    repeat.fired_stamp = stamp_of(clk(kFriday, 5, 7, 0));
    assert(!alarm_entry_due(repeat, clk(kFriday, 5, 7, 0, 30)));
    assert(!alarm_entry_due(repeat, clk(kFriday, 5, 7, 2)));
    // 第二天照常响。
    assert(alarm_entry_due(repeat, clk(kFriday + 1, 6, 7, 0)));
}

void test_due_weekdays_and_midnight()
{
    const int32_t armed = stamp_of(clk(kFriday - 7, 5, 0, 0));
    // 工作日闹钟：周六、周日不响。
    AlarmEntry workday = make_entry(7, 0, kAlarmWeekdayWorkdays, armed);
    assert(alarm_entry_due(workday, clk(kFriday, 5, 7, 0)));
    assert(!alarm_entry_due(workday, clk(kFriday + 1, 6, 7, 0)));
    assert(!alarm_entry_due(workday, clk(kFriday + 2, 0, 7, 0)));
    assert(alarm_entry_due(workday, clk(kFriday + 3, 1, 7, 0)));

    // 23:59 的周五闹钟，宽限期跨过午夜：周六 00:01 仍应算周五的计划到点。
    AlarmEntry late_night = make_entry(23, 59, 1U << 5, armed);
    assert(alarm_entry_due(late_night, clk(kFriday, 5, 23, 59)));
    assert(alarm_entry_due(late_night, clk(kFriday + 1, 6, 0, 1)));
    assert(!alarm_entry_due(late_night, clk(kFriday + 1, 6, 0, 2)));
    // 只设了周六的 23:59，周六 00:01 不应响（昨天是周五，不在掩码内）。
    AlarmEntry saturday_only = make_entry(23, 59, 1U << 6, armed);
    assert(!alarm_entry_due(saturday_only, clk(kFriday + 1, 6, 0, 1)));

    // 单次闹钟跨午夜也按同样的宽限期处理。
    AlarmEntry once_late = make_entry(23, 59, kAlarmWeekdayOnce, stamp_of(clk(kFriday, 5, 23, 0)));
    assert(alarm_entry_due(once_late, clk(kFriday + 1, 6, 0, 1)));
}

void test_collect_and_mark_fired()
{
    AlarmList list = make_list();
    const int32_t armed = stamp_of(clk(kFriday, 5, 6, 0));
    alarm_list_add(&list, 7, 0, kAlarmWeekdayOnce, "单次", armed);
    alarm_list_add(&list, 7, 0, kAlarmWeekdayAll, "每天", armed);
    alarm_list_add(&list, 7, 30, kAlarmWeekdayAll, "晚些", armed);

    uint8_t due[kAlarmMaxCount] = {};
    const AlarmLocalClock now = clk(kFriday, 5, 7, 0, 10);
    // 同一分钟两条一起到点，只有这两条。
    assert(alarm_list_collect_due(list, now, due, sizeof(due)) == 2);
    // 容量限制。
    uint8_t one[1] = {};
    assert(alarm_list_collect_due(list, now, one, 1) == 1);
    assert(alarm_list_collect_due(list, now, nullptr, 0) == 0);

    alarm_list_mark_fired(&list, due, 2, stamp_of(now));
    int once_index = -1;
    int daily_index = -1;
    for (int i = 0; i < list.count; ++i) {
        if (strcmp(list.entries[i].label, "单次") == 0) {
            once_index = i;
        }
        if (strcmp(list.entries[i].label, "每天") == 0) {
            daily_index = i;
        }
    }
    assert(!list.entries[once_index].enabled);   // 单次：响完停用
    assert(list.entries[daily_index].enabled);   // 周期：保持启用
    assert(alarm_list_collect_due(list, now, due, sizeof(due)) == 0);
    // 越界下标被忽略。
    uint8_t bad[1] = {200};
    alarm_list_mark_fired(&list, bad, 1, 1);

    // 次日只有周期闹钟再响。
    const AlarmLocalClock tomorrow = clk(kFriday + 1, 6, 7, 0);
    assert(alarm_list_collect_due(list, tomorrow, due, sizeof(due)) == 1);
    assert(strcmp(list.entries[due[0]].label, "每天") == 0);
}

void test_arm_unarmed()
{
    AlarmList list = make_list();
    alarm_list_add(&list, 7, 0, kAlarmWeekdayAll, "", kAlarmStampNever);
    alarm_list_add(&list, 8, 0, kAlarmWeekdayAll, "", kAlarmStampNever);
    list.entries[1].enabled = false;
    // 时间可信之前，这些条目永远不会到点。
    uint8_t due[kAlarmMaxCount];
    assert(alarm_list_collect_due(list, clk(kFriday, 5, 7, 0), due, sizeof(due)) == 0);
    // 上膛时只处理启用的条目，且之后只对未来的计划生效。
    const AlarmLocalClock now = clk(kFriday, 5, 7, 0);
    alarm_list_arm_unarmed(&list, stamp_of(now));
    assert(list.entries[0].fired_stamp == stamp_of(now));
    assert(list.entries[1].fired_stamp == kAlarmStampNever);
    assert(alarm_list_collect_due(list, now, due, sizeof(due)) == 0);
    assert(alarm_list_collect_due(list, clk(kFriday + 1, 6, 7, 0), due, sizeof(due)) == 1);
}

void test_next_wait()
{
    AlarmList list = make_list();
    const int32_t armed = stamp_of(clk(kFriday, 5, 0, 0));
    assert(alarm_list_next_wait_ms(list, clk(kFriday, 5, 6, 0)) == -1); // 空列表

    alarm_list_add(&list, 7, 0, kAlarmWeekdayAll, "", armed);
    // 6:59:30 → 距 7:00:00 还有 30 秒。
    assert(alarm_list_next_wait_ms(list, clk(kFriday, 5, 6, 59, 30)) == 30000);
    assert(alarm_list_next_wait_ms(list, clk(kFriday, 5, 6, 59, 30, 250)) == 29750);
    // 7:00:00 正好到点：这一分钟已不算“未来”，下一次是明天。
    assert(alarm_list_next_wait_ms(list, clk(kFriday, 5, 7, 0)) == 24LL * 3600 * 1000 - 0);
    // 7:00:45：下一次是明天 7:00:00。
    assert(alarm_list_next_wait_ms(list, clk(kFriday, 5, 7, 0, 45)) ==
           24LL * 3600 * 1000 - 45000);

    // 取最近的一条。
    alarm_list_add(&list, 6, 30, kAlarmWeekdayAll, "", armed);
    assert(alarm_list_next_wait_ms(list, clk(kFriday, 5, 6, 0)) == 30LL * 60 * 1000);

    // 已处理（fired）的计划不再等待。
    AlarmList fired = make_list();
    alarm_list_add(&fired, 7, 0, kAlarmWeekdayOnce, "", armed);
    fired.entries[0].fired_stamp = stamp_of(clk(kFriday, 5, 7, 0));
    // 单次闹钟已响过且被 mark_fired 停用的情形：
    fired.entries[0].enabled = false;
    assert(alarm_list_next_wait_ms(fired, clk(kFriday, 5, 7, 0, 30)) == -1);

    // 仅周一：周五 → 下周一 7:00 = 3 天后。
    AlarmList monday = make_list();
    alarm_list_add(&monday, 7, 0, 1U << 1, "", armed);
    assert(alarm_list_next_wait_ms(monday, clk(kFriday, 5, 7, 0)) ==
           3LL * 24 * 3600 * 1000);
    // 仅周五且今天已过：下周五 = 7 天后（用满 look-ahead）。
    AlarmList friday = make_list();
    alarm_list_add(&friday, 7, 0, 1U << 5, "", armed);
    assert(alarm_list_next_wait_ms(friday, clk(kFriday, 5, 7, 0, 1)) ==
           7LL * 24 * 3600 * 1000 - 1000);
    // 只有停用条目 → 没有等待。
    friday.entries[0].enabled = false;
    assert(alarm_list_next_wait_ms(friday, clk(kFriday, 5, 6, 0)) == -1);
}

void test_targets_minute_after()
{
    AlarmList list = make_list();
    const int32_t armed = stamp_of(clk(kFriday, 5, 0, 0));
    alarm_list_add(&list, 7, 0, kAlarmWeekdayOnce, "", armed);
    // 6:50 开始 10 分钟 → 落在 7:00，冲突。
    assert(alarm_list_targets_minute_after(list, clk(kFriday, 5, 6, 50), 10 * 60 * 1000));
    // 同一分钟内的秒数不影响：7:00:30 到期仍是 7:00 这一分钟。
    assert(alarm_list_targets_minute_after(list, clk(kFriday, 5, 6, 50, 15), 10 * 60 * 1000 + 15000));
    assert(!alarm_list_targets_minute_after(list, clk(kFriday, 5, 6, 50), 11 * 60 * 1000));
    assert(!alarm_list_targets_minute_after(list, clk(kFriday, 5, 6, 50), 0));

    // 单次闹钟已过今天的时刻：下一次是明天，所以“今天 7:00”那一分钟不冲突，明天的才冲突。
    assert(!alarm_list_targets_minute_after(list, clk(kFriday, 5, 7, 10), 60 * 1000));
    assert(alarm_list_targets_minute_after(list, clk(kFriday, 5, 6, 0), 25 * 3600 * 1000) == false);
    assert(alarm_list_targets_minute_after(list, clk(kFriday, 5, 7, 10), 23 * 3600 * 1000 + 50 * 60 * 1000));

    // 周期闹钟：看延后那一天的星期。
    AlarmList weekly = make_list();
    alarm_list_add(&weekly, 7, 0, kAlarmWeekdayWorkdays, "", armed);
    // 周五 23:00 + 8 小时 = 周六 7:00，周六不在工作日内。
    assert(!alarm_list_targets_minute_after(weekly, clk(kFriday, 5, 23, 0), 8 * 3600 * 1000));
    // 周日 23:00 + 8 小时 = 周一 7:00，命中。
    assert(alarm_list_targets_minute_after(weekly, clk(kFriday + 2, 0, 23, 0), 8 * 3600 * 1000));

    // 停用的条目不参与冲突。
    weekly.entries[0].enabled = false;
    assert(!alarm_list_targets_minute_after(weekly, clk(kFriday + 2, 0, 23, 0), 8 * 3600 * 1000));
}

} // namespace

int main()
{
    test_clock_conversion();
    test_label_sanitize();
    test_repeat_text();
    test_weekday_rules();
    test_add_and_ordering();
    test_full_list_and_stale_replacement();
    test_ids_are_unique_and_wrap();
    test_remove_enable_clear();
    test_due_basic_and_grace();
    test_due_not_refired_and_late_set();
    test_due_weekdays_and_midnight();
    test_collect_and_mark_fired();
    test_arm_unarmed();
    test_next_wait();
    test_targets_minute_after();
    puts("alarm_list_policy_host_test: ok");
    return 0;
}
