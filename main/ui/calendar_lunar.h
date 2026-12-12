// 声明日历页使用的农历和节日计算接口。
#pragma once

#include <stddef.h>
#include <time.h>

constexpr size_t kCalendarLunarSubtextSize = 16;

struct CalendarDayInfo {
    int year = 0;
    int month = 0;
    int day = 0;
    int lunar_year = 0;
    int lunar_month = 0;
    int lunar_day = 0;
    bool lunar_leap = false;
    char subtext[kCalendarLunarSubtextSize] = {};
    // true 表示 subtext 只是“旧M/D”这类兜底文字：日历格（约 3 个字宽）放不下，只适合日期卡片使用。
    bool subtext_is_old_calendar = false;
};

bool calendar_day_info(const struct tm &local, CalendarDayInfo *info);
int calendar_days_in_month(int year, int month);
int calendar_first_weekday(int year, int month);
