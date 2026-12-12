// 实现看板使用的纯公历日期工具。
#include "dashboard_date.h"

#include <limits.h>

namespace {
bool leap_year(int y)
{
    return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
}

int days_in_month(int y, int m)
{
    static const int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return m == 2 && leap_year(y) ? 29 : kDays[m - 1];
}
} // namespace

bool civil_date_valid(int year, int month, int day)
{
    return year >= 1970 && year <= 2200 && month >= 1 && month <= 12 && day >= 1 &&
           day <= days_in_month(year, month);
}

uint32_t civil_date_pack(int year, int month, int day)
{
    return civil_date_valid(year, month, day) ? static_cast<uint32_t>(year * 10000 + month * 100 + day)
                                              : kNoDate;
}

bool civil_date_unpack(uint32_t packed, CivilDate *out)
{
    const int y = static_cast<int>(packed / 10000);
    const int m = static_cast<int>(packed / 100 % 100);
    const int d = static_cast<int>(packed % 100);
    if (!civil_date_valid(y, m, d)) {
        return false;
    }
    if (out) {
        *out = {y, m, d};
    }
    return true;
}

// Howard Hinnant 的 days_from_civil 算法。
int32_t civil_days_from_date(int year, int month, int day)
{
    year -= month <= 2;
    const int era = (year >= 0 ? year : year - 399) / 400;
    const int yoe = year - era * 400;
    const int doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

CivilDate civil_date_from_days(int32_t z)
{
    z += 719468;
    const int era = (z >= 0 ? z : z - 146096) / 146097;
    const int doe = z - era * 146097;
    const int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int y = yoe + era * 400;
    const int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int mp = (5 * doy + 2) / 153;
    const int d = doy - (153 * mp + 2) / 5 + 1;
    const int m = mp + (mp < 10 ? 3 : -9);
    y += m <= 2;
    return {y, m, d};
}

int civil_weekday(int year, int month, int day)
{
    const int32_t days = civil_days_from_date(year, month, day);
    const int w = static_cast<int>((days + 4) % 7); // 1970-01-01 是周四
    return w < 0 ? w + 7 : w;
}

int32_t civil_days_between(uint32_t a, uint32_t b)
{
    CivilDate da;
    CivilDate db;
    if (!civil_date_unpack(a, &da) || !civil_date_unpack(b, &db)) {
        return INT32_MIN;
    }
    return civil_days_from_date(db.year, db.month, db.day) - civil_days_from_date(da.year, da.month, da.day);
}

namespace {
// 从 *p 读最多 max_digits 位数字，返回位数（0 表示没读到）。
int read_number(const char **p, int max_digits, int *value)
{
    int n = 0;
    int v = 0;
    while (n < max_digits && **p >= '0' && **p <= '9') {
        v = v * 10 + (**p - '0');
        ++(*p);
        ++n;
    }
    *value = v;
    return n;
}
} // namespace

uint32_t civil_parse_date(const char *text, uint32_t today)
{
    if (!text) {
        return kNoDate;
    }
    while (*text == ' ') {
        ++text;
    }
    const char *p = text;
    int a = 0;
    const int a_digits = read_number(&p, 8, &a);
    if (a_digits == 8 && (*p == '\0' || *p == ' ')) {
        return civil_date_pack(a / 10000, a / 100 % 100, a % 100);
    }
    if (a_digits == 4 && (*p == '-' || *p == '/')) {
        ++p;
        int m = 0;
        int d = 0;
        if (read_number(&p, 2, &m) == 0 || (*p != '-' && *p != '/')) {
            return kNoDate;
        }
        ++p;
        if (read_number(&p, 2, &d) == 0 || (*p != '\0' && *p != ' ')) {
            return kNoDate;
        }
        return civil_date_pack(a, m, d);
    }
    if ((a_digits == 1 || a_digits == 2) && (*p == '-' || *p == '/')) {
        ++p;
        int d = 0;
        if (read_number(&p, 2, &d) == 0 || (*p != '\0' && *p != ' ')) {
            return kNoDate;
        }
        CivilDate now;
        if (!civil_date_unpack(today, &now)) {
            return kNoDate;
        }
        // 取不早于今天的最近一个合法日期（2/29 会顺延到下一个闰年）。
        for (int year = now.year; year <= now.year + 8; ++year) {
            const uint32_t result = civil_date_pack(year, a, d);
            if (result != kNoDate && result >= today) {
                return result;
            }
        }
        return kNoDate;
    }
    return kNoDate;
}
