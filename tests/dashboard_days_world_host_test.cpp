// 校验倒数日规则与世界时钟换算（含夏令时边界）。
#include "dashboard_config.h"
#include "dashboard_date.h"
#include "dashboard_days.h"
#include "world_clock.h"

#include <assert.h>
#include <limits.h>
#include <string.h>

namespace {
constexpr uint32_t kToday = 20261212;

int64_t epoch(int y, int mo, int d, int h, int mi)
{
    return static_cast<int64_t>(civil_days_from_date(y, mo, d)) * 86400 + h * 3600 + mi * 60;
}

void test_days()
{
    DaysList list;
    assert(days_add(&list, "生日", 20261225) == DaysAddStatus::kOk);
    assert(days_add(&list, "考试", 20261215) == DaysAddStatus::kOk);
    assert(days_add(&list, "旅行", 20270101) == DaysAddStatus::kOk);
    assert(days_add(&list, "纪念日", 20261201) == DaysAddStatus::kOk); // 已过
    assert(days_add(&list, "生日", 20261225) == DaysAddStatus::kDuplicate);
    assert(days_add(&list, "生日", 20261226) == DaysAddStatus::kOk && list.count == 4); // 同名改日期
    assert(days_add(&list, "", 20261226) == DaysAddStatus::kInvalidName);
    assert(days_add(&list, "一二三四五六七八九", 20261226) == DaysAddStatus::kInvalidName); // 9 字
    assert(days_add(&list, "毕业", 20261340) == DaysAddStatus::kBadDate);
    int idx[kDaysMaxItems];
    assert(days_sorted_indices(list, kToday, idx) == 3);
    assert(strcmp(list.items[idx[0]].name, "考试") == 0 && strcmp(list.items[idx[1]].name, "生日") == 0 &&
           strcmp(list.items[idx[2]].name, "旅行") == 0);
    assert(days_remaining(list.items[idx[0]], kToday) == 3);
    assert(days_remaining(list.items[3], kToday) == -11);
    assert(days_purge_past(&list, kToday) == 1 && list.count == 3);
    assert(days_find(list, "旅") >= 0 && days_find(list, "没有") == -1);
    for (int i = list.count; i < kDaysMaxItems; ++i) {
        char name[8];
        name[0] = 'a' + i;
        name[1] = 0;
        assert(days_add(&list, name, 20270301) == DaysAddStatus::kOk);
    }
    assert(days_add(&list, "满", 20270301) == DaysAddStatus::kFull);
    // 今天本身（剩 0 天）要显示。
    DaysList today;
    days_add(&today, "今天", kToday);
    assert(days_sorted_indices(today, kToday, idx) == 1 && days_remaining(today.items[0], kToday) == 0);
    uint8_t buf[kDaysCodecMaxBytes];
    const size_t n = days_encode(list, buf, sizeof(buf));
    DaysList back;
    assert(n > 0 && days_decode(buf, n, &back) && back.count == list.count);
    assert(strcmp(back.items[0].name, list.items[0].name) == 0 && back.items[0].date == list.items[0].date);
    DaysList keep = back;
    assert(!days_decode(buf, n - 1, &keep) && keep.count == back.count);
    uint8_t bad_date[] = {1, 1, 1, 0, 0, 0, 1, 'x'};
    assert(!days_decode(bad_date, sizeof(bad_date), &keep));
    assert(!days_decode(buf, 1, &keep));
}

void test_world_basic()
{
    assert(world_city_count() == 12 && !world_city_by_id(12) && !world_city_by_id(-1));
    for (int i = 0; i < world_city_count(); ++i) {
        assert(world_city_by_id(i)->id == i);
    }
    uint8_t ids[kWorldClockSlots];
    world_clock_default_ids(ids);
    assert(world_clock_ids_valid(ids));
    ids[1] = ids[0];
    assert(!world_clock_ids_valid(ids));
    ids[1] = 99;
    assert(!world_clock_ids_valid(ids));
    // 2026-12-12 04:00 UTC：北京 12:00、东京 13:00、伦敦 04:00（冬令）、纽约 前一天 23:00。
    const int64_t t = epoch(2026, 12, 12, 4, 0);
    WorldLocalTime tokyo = world_city_local_time(*world_city_by_id(1), t, 480);
    assert(tokyo.hour == 13 && tokyo.minute == 0 && tokyo.day == 12 && tokyo.day_diff == 0 && !tokyo.dst_active);
    WorldLocalTime london = world_city_local_time(*world_city_by_id(6), t, 480);
    assert(london.hour == 4 && london.day_diff == 0 && !london.dst_active);
    WorldLocalTime ny = world_city_local_time(*world_city_by_id(8), t, 480);
    assert(ny.hour == 23 && ny.day == 11 && ny.day_diff == -1 && ny.weekday == 5);
    // 悉尼 12 月是夏令时：UTC+11 -> 15:00。
    WorldLocalTime sydney = world_city_local_time(*world_city_by_id(4), t, 480);
    assert(sydney.hour == 15 && sydney.dst_active && sydney.offset_min == 660);
    // 新德里 +5:30
    WorldLocalTime delhi = world_city_local_time(*world_city_by_id(11), t, 480);
    assert(delhi.hour == 9 && delhi.minute == 30);
}

void test_world_dst()
{
    const WorldCity &ny = *world_city_by_id(8);
    const WorldCity &london = *world_city_by_id(6);
    const WorldCity &sydney = *world_city_by_id(4);
    bool dst = false;
    // 美国 2026：3/8 02:00 开始，11/1 02:00 结束。纽约冬令 UTC-5，夏令 UTC-4。
    assert(world_city_offset_min(ny, epoch(2026, 3, 8, 6, 59), &dst) == -300 && !dst);
    assert(world_city_offset_min(ny, epoch(2026, 3, 8, 7, 0), &dst) == -240 && dst);
    assert(world_city_offset_min(ny, epoch(2026, 11, 1, 5, 59), &dst) == -240 && dst);
    assert(world_city_offset_min(ny, epoch(2026, 11, 1, 6, 0), &dst) == -300 && !dst);
    // 欧洲 2026：3/29 01:00 UTC 开始，10/25 01:00 UTC 结束。
    assert(world_city_offset_min(london, epoch(2026, 3, 29, 0, 59), &dst) == 0 && !dst);
    assert(world_city_offset_min(london, epoch(2026, 3, 29, 1, 0), &dst) == 60 && dst);
    assert(world_city_offset_min(london, epoch(2026, 10, 25, 0, 59), &dst) == 60 && dst);
    assert(world_city_offset_min(london, epoch(2026, 10, 25, 1, 0), &dst) == 0 && !dst);
    // 澳洲 2026：4/5 03:00 夏令时 = 02:00 标准时间结束，10/4 02:00 标准时间开始。
    assert(world_city_offset_min(sydney, epoch(2026, 1, 15, 0, 0), &dst) == 660 && dst);
    assert(world_city_offset_min(sydney, epoch(2026, 4, 4, 15, 59), &dst) == 660 && dst);  // 4/5 02:59 本地
    assert(world_city_offset_min(sydney, epoch(2026, 4, 4, 16, 0), &dst) == 600 && !dst);  // 4/5 02:00 标准
    assert(world_city_offset_min(sydney, epoch(2026, 7, 1, 0, 0), &dst) == 600 && !dst);
    assert(world_city_offset_min(sydney, epoch(2026, 10, 3, 15, 59), &dst) == 600 && !dst);
    assert(world_city_offset_min(sydney, epoch(2026, 10, 3, 16, 0), &dst) == 660 && dst);
    // 无夏令时城市全年不变；跨年和 1970 之前不崩。
    const WorldCity &tokyo = *world_city_by_id(1);
    assert(world_city_offset_min(tokyo, epoch(2026, 7, 1, 0, 0), &dst) == 540 && !dst);
    WorldLocalTime ny_new_year = world_city_local_time(ny, epoch(2027, 1, 1, 3, 0), 480);
    assert(ny_new_year.year == 2026 && ny_new_year.month == 12 && ny_new_year.day == 31 && ny_new_year.hour == 22);
    WorldLocalTime early = world_city_local_time(ny, -86400LL * 400, 480);
    assert(early.year == 1968 && early.month >= 1 && early.hour >= 0 && early.hour < 24);
    // 参照时区是纽约时，东京是“明天”。
    WorldLocalTime ahead = world_city_local_time(tokyo, epoch(2026, 12, 12, 20, 0), -300);
    assert(ahead.day == 13 && ahead.day_diff == 1);
}
void test_city_names()
{
    assert(world_city_find_by_name("东京") == 1 && world_city_find_by_name("東京") == 1 &&
           world_city_find_by_name("tokyo") == 1 && world_city_find_by_name("TOKYO time") == 1);
    assert(world_city_find_by_name("纽约时间") == 8 && world_city_find_by_name("new york") == 8 &&
           world_city_find_by_name("ニューヨーク") == 8);
    assert(world_city_find_by_name("伦敦") == 6 && world_city_find_by_name("London") == 6);
    assert(world_city_find_by_name("火星") == -1 && world_city_find_by_name("") == -1 && world_city_find_by_name(nullptr) == -1);
    for (int i = 0; i < world_city_count(); ++i) {
        assert(world_city_find_by_name(tr(world_city_by_id(i)->name, Language::kZh)) == i);
        assert(world_city_find_by_name(tr(world_city_by_id(i)->name, Language::kJa)) == i);
    }
}

void test_parse_date()
{
    assert(civil_parse_date("2026-12-25", kToday) == 20261225);
    assert(civil_parse_date("2026/1/5", kToday) == 20260105);
    assert(civil_parse_date("20270101", kToday) == 20270101);
    assert(civil_parse_date("12-25", kToday) == 20261225);       // 今年还没到
    assert(civil_parse_date("12/12", kToday) == 20261212);       // 就是今天
    assert(civil_parse_date("3-8", kToday) == 20270308);         // 已过 -> 明年
    assert(civil_parse_date("2-29", 20261212) == 20280229);      // 2027 年没有 2/29，顺延到下一个闰年
    assert(civil_parse_date("2-30", 20261212) == 0 && civil_parse_date("4-31", 20261212) == 0);
    assert(civil_parse_date("2-29", 20231212) == 20240229);      // 闰年顺延到明年
    assert(civil_parse_date("", kToday) == 0 && civil_parse_date(nullptr, kToday) == 0);
    assert(civil_parse_date("abc", kToday) == 0 && civil_parse_date("2026-13-01", kToday) == 0);
    assert(civil_parse_date("2026-12-32", kToday) == 0 && civil_parse_date("2026-12", kToday) == 0);
    assert(civil_parse_date("12-25-", kToday) == 0 && civil_parse_date("1225", kToday) == 0);
    assert(civil_parse_date("2026-12-25x", kToday) == 0);
    assert(civil_parse_date("12-25", 0) == 0); // 今天未知时不能猜年份
}

void test_config()
{
    DashboardConfig c = dashboard_config_default();
    assert(dashboard_config_valid(c) && c.world_ids[0] == 1 && c.world_ids[1] == 6 && c.world_ids[2] == 8);
    c.simple_mode = true;
    c.news_enabled = true;
    c.news_alt_source = true;
    c.pet_kind = 2;
    strlcpy(c.pet_name, "小橘猫咪", sizeof(c.pet_name));
    uint8_t buf[kDashConfigMaxBytes];
    const size_t n = dashboard_config_encode(c, buf, sizeof(buf));
    assert(n > 0 && n <= kDashConfigMaxBytes);
    DashboardConfig back;
    assert(dashboard_config_decode(buf, n, &back) && back.simple_mode && back.news_enabled && back.news_alt_source && back.pet_kind == 2 &&
           strcmp(back.pet_name, "小橘猫咪") == 0 && back.world_ids[2] == 8);
    DashboardConfig keep = back;
    assert(!dashboard_config_decode(buf, n - 1, &keep) && keep.simple_mode);
    buf[1] = 99; // 不存在的城市
    assert(!dashboard_config_decode(buf, n, &keep));
    buf[1] = 1;
    buf[2] = 1; // 与第 1 个重复
    assert(!dashboard_config_decode(buf, n, &keep));
    buf[2] = 6;
    buf[4] = 0x18; // 造型编号 3 不存在
    assert(!dashboard_config_decode(buf, n, &keep));
    buf[4] = 0x40; // 未定义的标志位
    assert(!dashboard_config_decode(buf, n, &keep));
    DashboardConfig bad = dashboard_config_default();
    strlcpy(bad.pet_name, "a\nb", sizeof(bad.pet_name)); // 含控制字符（名字缓冲只有 12 字节，过长会先被截断）
    assert(!dashboard_config_valid(bad) && dashboard_config_encode(bad, buf, sizeof(buf)) == 0);
    DashboardConfig dup = dashboard_config_default();
    dup.world_ids[1] = dup.world_ids[0];
    assert(dashboard_config_encode(dup, buf, sizeof(buf)) == 0);
    assert(dashboard_config_encode(c, buf, 3) == 0);
}
} // namespace

int main()
{
    test_days();
    test_world_basic();
    test_world_dst();
    test_city_names();
    test_parse_date();
    test_config();
    return 0;
}
