// 校验日历副文本：中文保持原有节日/节气/农历，日语显示日本祝日、二十四节气和旧历月日。
#include "app_language.h"
#include "calendar_lunar.h"

#include <assert.h>
#include <string.h>
#include <time.h>

namespace {
CalendarDayInfo info_for(int year, int month, int day)
{
    struct tm local = {};
    local.tm_year = year - 1900;
    local.tm_mon = month - 1;
    local.tm_mday = day;
    local.tm_hour = 12;
    mktime(&local);
    CalendarDayInfo info;
    calendar_day_info(local, &info);
    return info;
}

bool is(int y, int m, int d, const char *expected)
{
    return strcmp(info_for(y, m, d).subtext, expected) == 0;
}

void test_zh_unchanged()
{
    language_set(Language::kZh);
    assert(is(2026, 1, 1, "元旦"));
    assert(is(2026, 10, 1, "国庆"));
    assert(is(2026, 3, 21, "春分") || is(2026, 3, 20, "春分")); // 中文沿用原节气表
    assert(is(2026, 2, 17, "春节"));
}

void test_ja_holidays()
{
    language_set(Language::kJa);
    assert(is(2026, 1, 1, "元日"));
    assert(is(2026, 1, 12, "成人"));   // 1 月第 2 个周一
    assert(!is(2026, 1, 5, "成人"));
    assert(is(2026, 2, 11, "建国"));
    assert(is(2026, 5, 4, "みどり"));
    assert(is(2026, 5, 5, "こども"));
    assert(is(2026, 7, 20, "海の日")); // 7 月第 3 个周一
    assert(is(2026, 9, 21, "敬老"));
    assert(is(2026, 10, 12, "体育"));
    assert(is(2026, 12, 31, "大晦日"));
    assert(!is(2026, 7, 13, "海の日")); // 第 2 个周一
}

void test_ja_solar_terms_and_old_calendar()
{
    language_set(Language::kJa);
    assert(is(2026, 3, 20, "春分")); // 日本以公式计算：3/20（节气表会给出 3/21）
    assert(!is(2026, 3, 21, "春分"));
    assert(is(2026, 9, 23, "秋分"));
    assert(is(2025, 3, 20, "春分"));
    assert(is(2025, 9, 23, "秋分"));
    assert(is(2026, 3, 5, "啓蟄") || is(2026, 3, 6, "啓蟄"));    // 惊蛰在日本写作“啓蟄”
    assert(is(2026, 6, 6, "芒種") || is(2026, 6, 5, "芒種"));
    const CalendarDayInfo plain = info_for(2026, 6, 10);
    assert(strncmp(plain.subtext, "旧", 3) == 0);
    assert(strchr(plain.subtext, '/') != nullptr);
    assert(strlen(plain.subtext) < kCalendarLunarSubtextSize);
    assert(plain.subtext_is_old_calendar);
    assert(!info_for(2026, 1, 1).subtext_is_old_calendar);
}

void test_name_length_fits_cells()
{
    language_set(Language::kJa);
    // 日期卡片 112px/24px=4 字，日历格约 48px/16px=3 字；日语名称不超过 3 个汉字/假名（Xmas 为 ASCII）。
    for (int month = 1; month <= 12; ++month) {
        for (int day = 1; day <= calendar_days_in_month(2026, month); ++day) {
            const CalendarDayInfo info = info_for(2026, month, day);
            assert(info.subtext[0] != '\0');
            assert(strlen(info.subtext) <= 12);
        }
    }
}
} // namespace

int main()
{
    test_zh_unchanged();
    test_ja_holidays();
    test_ja_solar_terms_and_old_calendar();
    test_name_length_fits_cells();
    language_set(Language::kZh);
    return 0;
}
