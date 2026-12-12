// 实现世界时钟的城市表、夏令时规则和时间换算。
#include "world_clock.h"

#include "dashboard_date.h"

#include <ctype.h>
#include <string.h>

namespace {
constexpr WorldCity kCities[] = {
    {0, Str::CityBeijing, 480, DstRule::kNone},   {1, Str::CityTokyo, 540, DstRule::kNone},
    {2, Str::CitySeoul, 540, DstRule::kNone},     {3, Str::CitySingapore, 480, DstRule::kNone},
    {4, Str::CitySydney, 600, DstRule::kAu},      {5, Str::CityDubai, 240, DstRule::kNone},
    {6, Str::CityLondon, 0, DstRule::kEu},        {7, Str::CityParis, 60, DstRule::kEu},
    {8, Str::CityNewYork, -300, DstRule::kUs},    {9, Str::CityLosAngeles, -480, DstRule::kUs},
    {10, Str::CityBangkok, 420, DstRule::kNone},  {11, Str::CityDelhi, 330, DstRule::kNone},
};

int64_t floor_div(int64_t a, int64_t b)
{
    int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) {
        --q;
    }
    return q;
}

// 某月第 n 个周日（n>=1）或最后一个周日（n<0）是几号。
int sunday_of_month(int year, int month, int n)
{
    if (n > 0) {
        const int first_wd = civil_weekday(year, month, 1);
        return 1 + (7 - first_wd) % 7 + (n - 1) * 7;
    }
    static const int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int last = kDays[month - 1];
    if (month == 2 && ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0)) {
        last = 29;
    }
    const int wd = civil_weekday(year, month, last);
    return last - wd;
}

// 某日期 + 当天 UTC 分钟 -> UTC epoch 秒。
int64_t utc_epoch_of(int year, int month, int day, int utc_minute)
{
    return static_cast<int64_t>(civil_days_from_date(year, month, day)) * 86400 + utc_minute * 60LL;
}

bool dst_in_effect(const WorldCity &city, int64_t utc)
{
    if (city.dst == DstRule::kNone) {
        return false;
    }
    const int64_t std_local = utc + city.std_offset_min * 60LL;
    const int year = civil_date_from_days(static_cast<int32_t>(floor_div(std_local, 86400))).year;
    switch (city.dst) {
    case DstRule::kUs: {
        // 3 月第 2 个周日 02:00 本地标准时间 -> 11 月第 1 个周日 02:00 本地夏令时（= 01:00 标准时间）。
        const int64_t start = utc_epoch_of(year, 3, sunday_of_month(year, 3, 2), 2 * 60 - city.std_offset_min);
        const int64_t end = utc_epoch_of(year, 11, sunday_of_month(year, 11, 1), 1 * 60 - city.std_offset_min);
        return utc >= start && utc < end;
    }
    case DstRule::kEu: {
        // 3 月最后一个周日 01:00 UTC -> 10 月最后一个周日 01:00 UTC。
        const int64_t start = utc_epoch_of(year, 3, sunday_of_month(year, 3, -1), 60);
        const int64_t end = utc_epoch_of(year, 10, sunday_of_month(year, 10, -1), 60);
        return utc >= start && utc < end;
    }
    case DstRule::kAu: {
        // 南半球：10 月第 1 个周日 02:00 标准时间 -> 次年 4 月第 1 个周日 03:00 夏令时（= 02:00 标准时间）。
        const int64_t end = utc_epoch_of(year, 4, sunday_of_month(year, 4, 1), 2 * 60 - city.std_offset_min);
        const int64_t start = utc_epoch_of(year, 10, sunday_of_month(year, 10, 1), 2 * 60 - city.std_offset_min);
        return utc < end || utc >= start;
    }
    default:
        return false;
    }
}
constexpr const char *kEnglishNames[] = {"Beijing", "Tokyo", "Seoul", "Singapore", "Sydney", "Dubai",
                                         "London", "Paris", "New York", "Los Angeles", "Bangkok", "Delhi"};
static_assert(sizeof(kEnglishNames) / sizeof(kEnglishNames[0]) == sizeof(kCities) / sizeof(kCities[0]),
              "every city needs an English name");

bool contains_ci(const char *haystack, const char *needle)
{
    const size_t n = strlen(needle);
    if (n == 0) {
        return false;
    }
    for (const char *p = haystack; *p; ++p) {
        size_t i = 0;
        while (i < n && p[i] && tolower(static_cast<unsigned char>(p[i])) == tolower(static_cast<unsigned char>(needle[i]))) {
            ++i;
        }
        if (i == n) {
            return true;
        }
    }
    return false;
}
} // namespace

int world_city_find_by_name(const char *name)
{
    if (!name || name[0] == '\0') {
        return -1;
    }
    for (size_t i = 0; i < sizeof(kCities) / sizeof(kCities[0]); ++i) {
        // 用户说的话里包含城市名即可（“东京时间”“Tokyo time”）。
        if (contains_ci(name, tr(kCities[i].name, Language::kZh)) || contains_ci(name, tr(kCities[i].name, Language::kJa)) ||
            contains_ci(name, kEnglishNames[i])) {
            return kCities[i].id;
        }
    }
    return -1;
}

int world_city_count()
{
    return static_cast<int>(sizeof(kCities) / sizeof(kCities[0]));
}

const WorldCity *world_city_by_id(int id)
{
    return id >= 0 && id < world_city_count() ? &kCities[id] : nullptr;
}

void world_clock_default_ids(uint8_t out[kWorldClockSlots])
{
    out[0] = 1; // 东京
    out[1] = 6; // 伦敦
    out[2] = 8; // 纽约
}

bool world_clock_ids_valid(const uint8_t ids[kWorldClockSlots])
{
    for (int i = 0; i < kWorldClockSlots; ++i) {
        if (!world_city_by_id(ids[i])) {
            return false;
        }
        for (int j = 0; j < i; ++j) {
            if (ids[i] == ids[j]) {
                return false;
            }
        }
    }
    return true;
}

int world_city_offset_min(const WorldCity &city, int64_t utc_epoch, bool *dst_active)
{
    const bool dst = dst_in_effect(city, utc_epoch);
    if (dst_active) {
        *dst_active = dst;
    }
    return city.std_offset_min + (dst ? 60 : 0);
}

WorldLocalTime world_city_local_time(const WorldCity &city, int64_t utc_epoch, int ref_offset_min)
{
    WorldLocalTime t;
    t.offset_min = world_city_offset_min(city, utc_epoch, &t.dst_active);
    const int64_t local = utc_epoch + t.offset_min * 60LL;
    const int64_t days = floor_div(local, 86400);
    const int64_t secs = local - days * 86400;
    const CivilDate d = civil_date_from_days(static_cast<int32_t>(days));
    t.year = d.year;
    t.month = d.month;
    t.day = d.day;
    t.hour = static_cast<int>(secs / 3600);
    t.minute = static_cast<int>(secs % 3600 / 60);
    t.weekday = civil_weekday(d.year, d.month, d.day);
    const int64_t ref_days = floor_div(utc_epoch + ref_offset_min * 60LL, 86400);
    t.day_diff = static_cast<int>(days - ref_days);
    return t;
}
