// 实现各市场的交易时段表和美股夏令时换算。
#include "market_session.h"

#include <string.h>
#include <strings.h>

namespace {
// 自 1970-01-01 起的天数（公历，proleptic）。
int64_t days_from_civil(int64_t y, unsigned m, unsigned d)
{
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<int64_t>(doe) - 719468;
}

void civil_from_days(int64_t z, int64_t *y, unsigned *m, unsigned *d)
{
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t yy = static_cast<int64_t>(yoe) + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    *d = doy - (153 * mp + 2) / 5 + 1;
    *m = mp < 10 ? mp + 3 : mp - 9;
    *y = yy + (*m <= 2);
}

// 星期：0=周日 .. 6=周六。
int weekday_from_days(int64_t days)
{
    const int64_t w = (days + 4) % 7; // 1970-01-01 是周四
    return static_cast<int>(w < 0 ? w + 7 : w);
}

// 某月第 n 个周日的天数序号。
int64_t nth_sunday(int64_t year, unsigned month, int n)
{
    const int64_t first = days_from_civil(year, month, 1);
    const int wd = weekday_from_days(first);
    return first + ((7 - wd) % 7) + 7 * (n - 1);
}

// 美东偏移（秒）：3 月第二个周日 2:00 起夏令时，11 月第一个周日 2:00 止。
int us_offset_sec(time_t utc)
{
    int64_t year = 0;
    unsigned m = 0;
    unsigned d = 0;
    civil_from_days(static_cast<int64_t>(utc) / 86400, &year, &m, &d);
    // 切换瞬间：夏令时开始于 07:00 UTC（EST 2:00），结束于 06:00 UTC（EDT 2:00）。
    const int64_t start = nth_sunday(year, 3, 2) * 86400 + 7 * 3600;
    const int64_t end = nth_sunday(year, 11, 1) * 86400 + 6 * 3600;
    const bool dst = utc >= start && utc < end;
    return dst ? -4 * 3600 : -5 * 3600;
}

int offset_sec(MarketRegion region, time_t utc)
{
    switch (region) {
    case MarketRegion::kChina:
    case MarketRegion::kHongKong:
        return 8 * 3600;
    case MarketRegion::kJapan:
        return 9 * 3600;
    case MarketRegion::kUS:
        return us_offset_sec(utc);
    default:
        return 0;
    }
}

struct Hours {
    int pre;        // 盘前开始（分钟，当地）
    int open;       // 开盘
    int lunch_from; // 午休开始（无午休时为 -1）
    int lunch_to;
    int close;      // 收盘
    int post_end;   // 盘后结束
};

constexpr int hm(int h, int m)
{
    return h * 60 + m;
}

Hours hours_for(MarketRegion region)
{
    switch (region) {
    case MarketRegion::kChina:
        return {hm(9, 15), hm(9, 30), hm(11, 30), hm(13, 0), hm(15, 0), hm(24, 0)};
    case MarketRegion::kHongKong:
        return {hm(9, 0), hm(9, 30), hm(12, 0), hm(13, 0), hm(16, 0), hm(24, 0)};
    case MarketRegion::kJapan:
        return {hm(8, 0), hm(9, 0), hm(11, 30), hm(12, 30), hm(15, 30), hm(24, 0)};
    case MarketRegion::kUS:
        return {hm(4, 0), hm(9, 30), -1, -1, hm(16, 0), hm(20, 0)};
    default:
        return {};
    }
}

bool ends_with(const char *s, const char *suffix)
{
    const size_t n = strlen(s);
    const size_t k = strlen(suffix);
    return n >= k && strcasecmp(s + n - k, suffix) == 0;
}
} // namespace

MarketRegion market_region_for_symbol(const char *symbol)
{
    if (!symbol || symbol[0] == '\0') {
        return MarketRegion::kUnknown;
    }
    if (ends_with(symbol, ".SS") || ends_with(symbol, ".SZ")) {
        return MarketRegion::kChina;
    }
    if (strcasecmp(symbol, "^HSI") == 0) {
        return MarketRegion::kHongKong;
    }
    if (strcasecmp(symbol, "^N225") == 0) {
        return MarketRegion::kJapan;
    }
    if (strcasecmp(symbol, "^GSPC") == 0 || strcasecmp(symbol, "^IXIC") == 0 || strcasecmp(symbol, "^DJI") == 0) {
        return MarketRegion::kUS;
    }
    return MarketRegion::kUnknown;
}

MarketSession market_session_at(MarketRegion region, time_t now, time_t last_quote_time)
{
    if (region == MarketRegion::kUnknown || now <= 0) {
        return MarketSession::kUnknown;
    }
    const int off = offset_sec(region, now);
    const int64_t local = static_cast<int64_t>(now) + off;
    const int64_t day = local / 86400;
    const int minute = static_cast<int>((local % 86400) / 60);
    const int wd = weekday_from_days(day);
    if (wd == 0 || wd == 6) {
        return MarketSession::kClosed;
    }
    const Hours h = hours_for(region);
    if (minute < h.pre || minute >= h.post_end) {
        return MarketSession::kClosed;
    }
    // 节假日：本地已过开盘 + 盘前缓冲，但最新行情不是今天的，说明今天没开市。
    // 美股的盘后数据可能晚于午夜 UTC，按当地日期比较即可。
    if (minute >= h.open + 30 && last_quote_time > 0) {
        const int64_t quote_day = (static_cast<int64_t>(last_quote_time) + off) / 86400;
        if (quote_day < day) {
            return MarketSession::kClosed;
        }
    }
    if (minute < h.open) {
        return MarketSession::kPre;
    }
    if (h.lunch_from >= 0 && minute >= h.lunch_from && minute < h.lunch_to) {
        return MarketSession::kLunch;
    }
    if (minute < h.close) {
        return MarketSession::kOpen;
    }
    return MarketSession::kPost;
}
