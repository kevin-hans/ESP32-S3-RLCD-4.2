// 采集各模块的数据，组装 DashView，交给渲染器绘制到天气时钟页的看板 canvas。
#include "ui_dashboard.h"

#include "ui_dashboard_render.h"

#include "dashboard_alarm.h"
#include "dashboard_feed.h"
#include "market_session.h"
#include "market_sync_policy.h"
#include "dashboard_date.h"
#include "dashboard_state.h"
#include "dashboard_text.h"
#include "alarm_services.h"
#include "audio_services.h"
#include "app_language.h"
#include "i18n.h"
#include "local_sensor_state.h"
#include "pomodoro_services.h"
#include "qweather_icons.h"
#include "ui_canvas_primitives.h"
#include "ui_clock_header_objects.h"
#include "ui_clock_sensor_objects.h"
#include "ui_clock_surface_objects.h"
#include "ui_clock_weather_panel_objects.h"
#include "ui_page_state.h"
#include "ui_widgets.h"
#include "weather_state.h"
#include "world_clock.h"

#include <esp_attr.h>
#include <esp_timer.h>

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

namespace {
lv_obj_t *s_canvas = nullptr;
lv_color_t *s_buffer = nullptr;
bool s_force = true;
bool s_has_last = false;

EXT_RAM_BSS_ATTR DashView s_view;
EXT_RAM_BSS_ATTR DashView s_last_view;
EXT_RAM_BSS_ATTR DashboardData s_data;
EXT_RAM_BSS_ATTR WeatherData s_weather;
EXT_RAM_BSS_ATTR WeatherAlertData s_alert;
EXT_RAM_BSS_ATTR WeatherForecastData s_forecast;
EXT_RAM_BSS_ATTR WeatherAirData s_air;
EXT_RAM_BSS_ATTR AlarmList s_alarms;
EXT_RAM_BSS_ATTR CountdownList s_countdowns;

constexpr int kSevereRank = 4;
constexpr int kMinorRank = 2;

// 看板文本都是“放不下就截断”的显示用途，用 vsnprintf 包装避免编译器的截断告警当错误。
void fmt(char *dst, size_t n, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vsnprintf(dst, n, format, args);
    va_end(args);
}

template <size_t N>
void put(char (&dst)[N], const char *src)
{
    fmt(dst, N, "%s", src ? src : "");
}

const char *weekday_short(int wd)
{
    static const Str kNames[] = {Str::DashWd0, Str::DashWd1, Str::DashWd2, Str::DashWd3,
                                 Str::DashWd4, Str::DashWd5, Str::DashWd6};
    return tr(kNames[(wd % 7 + 7) % 7]);
}

// “今晚｜睡觉”：日期词 + 标签（标签过长截断）。
void alarm_line(const DashNextAlarm &next, char *out, size_t out_len)
{
    const char *part;
    if (next.day_offset == 0) {
        part = next.hour >= 18 ? tr(Str::DashPartTonight) : tr(Str::DashPartToday);
    } else if (next.day_offset == 1) {
        part = next.hour < 12 ? tr(Str::DashPartTomorrowAm) : tr(Str::DashPartTomorrow);
    } else {
        part = weekday_short(next.weekday);
    }
    char label[40];
    dashboard_short_label(next.label, 5, label, sizeof(label));
    if (label[0]) {
        fmt(out, out_len, "%s｜%s", part, label);
    } else {
        fmt(out, out_len, "%s", part);
    }
}

void until_text(int minutes, char *out, size_t out_len)
{
    if (minutes >= 24 * 60) {
        fmt(out, out_len, tr(Str::DashUntilD), minutes / (24 * 60));
    } else if (minutes >= 60) {
        fmt(out, out_len, tr(Str::DashUntilHM), minutes / 60, minutes % 60);
    } else {
        fmt(out, out_len, tr(Str::DashUntilM), minutes);
    }
}

// 指数显示名按当前语言取；不认识的代码退回配置里的名字。
const char *quote_name(const MarketSymbolEntry &entry)
{
    struct Known {
        const char *symbol;
        Str name;
    };
    static const Known kKnown[] = {
        {"000001.SS", Str::MktNameSSE}, {"399001.SZ", Str::MktNameSZSE}, {"399006.SZ", Str::MktNameChiNext},
        {"^HSI", Str::MktNameHSI},      {"^N225", Str::MktNameN225},     {"^GSPC", Str::MktNameSPX},
        {"^IXIC", Str::MktNameIXIC},    {"^DJI", Str::MktNameDJI},
    };
    for (const Known &k : kKnown) {
        if (strcasecmp(k.symbol, entry.symbol) == 0) {
            return tr(k.name);
        }
    }
    return entry.name;
}

// 该指数当前所处的交易时段文字（盘前/盘中/午休/盘后/休市）；无法判断时为空串。
const char *quote_session_text(const MarketSymbolEntry &entry, const MarketQuote &quote, time_t now)
{
    switch (market_session_at(market_region_for_symbol(entry.symbol), now, static_cast<time_t>(quote.market_time))) {
    case MarketSession::kPre:
        return tr(Str::MktSessionPre);
    case MarketSession::kOpen:
        return tr(Str::MktSessionOpen);
    case MarketSession::kLunch:
        return tr(Str::MktSessionLunch);
    case MarketSession::kPost:
        return tr(Str::MktSessionPost);
    case MarketSession::kClosed:
        return tr(Str::MktSessionClosed);
    default:
        return "";
    }
}

void add_row(DashView &v, const char *c0, const char *c1, const char *c2, uint8_t flags)
{
    if (v.row_count >= kDashViewRows) {
        return;
    }
    DashViewRow &r = v.rows[v.row_count++];
    put(r.c0, c0);
    put(r.c1, c1);
    put(r.c2, c2);
    r.flags = flags;
}

void fill_todo(DashView &v, const DashboardData &d, const DashboardClock &clock, int page)
{
    put(v.right_title, tr(Str::DashTodo));
    char sub[24];
    fmt(sub, sizeof(sub), tr(Str::DashTodoDoneFmt), todo_done_count(d.todo), d.todo.count);
    put(v.right_sub, sub);
    fmt(v.right_page, sizeof(v.right_page), "%d/%d", page + 1, todo_page_count(d.todo));
    TodoRow rows[kTodoRowsPerPage];
    const int n = todo_page_rows(d.todo, clock.today, page, rows);
    for (int i = 0; i < n; ++i) {
        uint8_t flags = kDashRowCheckbox;
        if (rows[i].kind == TodoRowKind::kDueToday) {
            flags |= kDashRowInverted;
        } else if (rows[i].kind == TodoRowKind::kDone) {
            flags |= kDashRowDone;
        }
        char text[kTodoTextMaxBytes + 1];
        strlcpy(text, d.todo.items[rows[i].index].text, sizeof(text));
        dashboard_truncate_chars(text, 9); // 右栏最多约 9 个字
        add_row(v, text, "", "", flags);
    }
}

void fill_days(DashView &v, const DashboardData &d, const DashboardClock &clock, int page)
{
    put(v.right_title, tr(Str::DashDays));
    int order[kDaysMaxItems];
    const int n = days_sorted_indices(d.days, clock.today, order);
    const int pages = (n + kDashRowsPerPage - 1) / kDashRowsPerPage;
    fmt(v.right_page, sizeof(v.right_page), "%d/%d", page + 1, pages > 0 ? pages : 1);
    for (int i = page * kDashRowsPerPage; i < n && v.row_count < kDashViewRows; ++i) {
        const DaysItem &item = d.days.items[order[i]];
        const int32_t left = days_remaining(item, clock.today);
        char value[16];
        if (left <= 0) {
            put(value, tr(Str::DashDaysToday));
        } else {
            fmt(value, sizeof(value), tr(Str::DashDaysFmt), static_cast<int>(left));
        }
        add_row(v, item.name, value, "", kDashRowBold);
    }
}

DashFeedSnapshot s_feed;

void age_text(char *out, size_t out_len, time_t now, time_t then)
{
    const long minutes = now > then ? static_cast<long>((now - then) / 60) : 0;
    if (minutes >= 60) {
        fmt(out, out_len, tr(Str::DashAgeHour), static_cast<int>(minutes / 60));
    } else {
        fmt(out, out_len, tr(Str::DashAgeMin), static_cast<int>(minutes));
    }
}

int quote_row_count()
{
    int n = 0;
    for (int i = 0; i < s_feed.config.count; ++i) {
        if (s_feed.quote_valid[i]) {
            ++n;
        }
    }
    return n;
}

void fill_quotes(DashView &v, const DashboardClock &clock, int page)
{
    put(v.right_title, tr(Str::DashQuotes));
    if (s_feed.quotes_ok_at == 0) {
        put(v.hint, tr(Str::DashNoQuotes));
        return;
    }
    time_t newest = 0;
    for (int i = 0; i < s_feed.config.count; ++i) {
        if (s_feed.quote_valid[i] && s_feed.quotes[i].market_time > newest) {
            newest = static_cast<time_t>(s_feed.quotes[i].market_time);
        }
    }
    const time_t now = static_cast<time_t>(clock.now);
    if (market_quotes_stale(now, s_feed.quotes_ok_at)) {
        put(v.right_sub, tr(Str::DashQuotesStale));
    } else if (newest > 0 && now - newest > kMarketIdleAfterSec) {
        put(v.right_sub, tr(Str::DashQuotesClosed));
    } else {
        age_text(v.right_sub, sizeof(v.right_sub), now, s_feed.quotes_ok_at);
    }
    // 行内涨跌幅不带 % 号（放不下），在标题行补一个 % 说明单位。
    char with_unit[sizeof(v.right_sub)];
    fmt(with_unit, sizeof(with_unit), "%% %s", v.right_sub);
    put(v.right_sub, with_unit);
    const int total = quote_row_count();
    const int pages = (total + kDashRowsPerPage - 1) / kDashRowsPerPage;
    fmt(v.right_page, sizeof(v.right_page), "%d/%d", page + 1, pages > 0 ? pages : 1);
    int seen = 0;
    for (int i = 0; i < s_feed.config.count && v.row_count < kDashViewRows; ++i) {
        if (!s_feed.quote_valid[i]) {
            continue;
        }
        if (seen++ < page * kDashRowsPerPage) {
            continue;
        }
        char price[24];
        char change[24];
        market_format_price(s_feed.quotes[i].price, price, sizeof(price));
        market_format_change(s_feed.quotes[i].change_pct, change, sizeof(change));
        const char *unsigned_change = (change[0] == '+' || change[0] == '-') ? change + 1 : change;
        // 去掉百分号：右栏只有约 159 px，三角形已表示涨跌，标题行不再重复单位。
        char *percent = strchr(change, '%');
        if (percent) {
            *percent = '\0';
        }
        uint8_t flags = 0;
        if (s_feed.quotes[i].change_pct > 0.0) {
            flags = kDashRowUp;
        } else if (s_feed.quotes[i].change_pct < 0.0) {
            flags = kDashRowDown;
        }
        add_row(v, quote_name(s_feed.config.entries[i]), price, unsigned_change, flags);
        if (v.row_count > 0) {
            v.rows[v.row_count - 1].session = static_cast<uint8_t>(market_session_at(
                market_region_for_symbol(s_feed.config.entries[i].symbol), now,
                static_cast<time_t>(s_feed.quotes[i].market_time)));
        }
    }
}

void fill_news(DashView &v, const DashboardClock &clock)
{
    put(v.takeover_title, tr(Str::DashNews));
    if (s_feed.news.count <= 0) {
        return;
    }
    const int index = static_cast<int>((clock.now / 24) % s_feed.news.count);
    put(v.takeover_text, s_feed.news.items[index]);
    put(v.takeover_sub, s_feed.news.summaries[index]);
    char age[16];
    age_text(age, sizeof(age), static_cast<time_t>(clock.now), s_feed.news_ok_at);
    fmt(v.takeover_meta, sizeof(v.takeover_meta), "%d/%d %s", index + 1, s_feed.news.count, age);
}

// 即将响铃一行的文字：名称（过长截断）+ 时间/倒计时。
void upcoming_texts(const DashUpcoming &item, char *name, size_t name_len, char *value, size_t value_len)
{
    dashboard_short_label(item.label, 5, name, name_len);
    if (item.is_countdown) {
        dashboard_format_clock(item.seconds_until, value, value_len);
        if (!name[0]) {
            fmt(name, name_len, "%s", tr(Str::DashCountdownShort));
        }
        return;
    }
    if (item.day_offset == 0) {
        fmt(value, value_len, "%02d:%02d", item.hour, item.minute);
    } else if (item.day_offset == 1) {
        fmt(value, value_len, "%s %02d:%02d", tr(Str::DashPartTomorrowShort), item.hour, item.minute);
    } else {
        fmt(value, value_len, "%s %02d:%02d", weekday_short(item.weekday), item.hour, item.minute);
    }
    if (!name[0]) {
        fmt(name, name_len, "%s", tr(Str::DashAlarmShort));
    }
}

void fill_upcoming(DashView &v, const DashboardClock &clock, int64_t now_us)
{
    put(v.right_title, tr(Str::DashUpcoming));
    DashUpcoming list[kDashViewRows];
    const int n = dashboard_upcoming(s_alarms, s_countdowns, now_us, clock.weekday, clock.hour * 60 + clock.minute, list,
                                     kDashViewRows);
    if (n == 0) {
        put(v.hint, tr(Str::DashNoAlarmHint));
        return;
    }
    for (int i = 0; i < n; ++i) {
        char name[40];
        char value[24];
        upcoming_texts(list[i], name, sizeof(name), value, sizeof(value));
        add_row(v, name, value, "", 0);
    }
}

// 左侧底部的倒计时小标签（最多 2 个）。
void fill_countdown_chips(DashView &v, int64_t now_us)
{
    for (int i = 0; i < s_countdowns.count && v.chip_count < 2; ++i) {
        const int64_t remaining = countdown_remaining_ms(s_countdowns.entries[i], now_us);
        if (remaining <= 0) {
            continue;
        }
        char name[24];
        char clock_text[16];
        dashboard_short_label(s_countdowns.entries[i].label, 3, name, sizeof(name));
        dashboard_format_clock((remaining + 999) / 1000, clock_text, sizeof(clock_text));
        fmt(v.chips[v.chip_count++], sizeof(v.chips[0]), "%s%s%s", name, name[0] ? " " : "", clock_text);
    }
}

void fill_left(DashView &v, const DashPlan &plan, const DashNextAlarm &next, const DashboardClock &clock, int64_t now_us)
{
    switch (plan.left) {
    case DashLeftMode::kNextAlarm: {
        // “还有X时Y分”较长，与 5 个字的标题挤在同一行会叠字：一小时以上改用短标题。
        put(v.left_caption, tr(next.minutes_until >= 60 ? Str::DashAlarmShort : Str::DashNextAlarm));
        fmt(v.left_big, sizeof(v.left_big), "%02d:%02d", next.hour, next.minute);
        alarm_line(next, v.left_line1, sizeof(v.left_line1));
        until_text(next.minutes_until, v.left_line2, sizeof(v.left_line2));
        fill_countdown_chips(v, now_us);
        break;
    }
    case DashLeftMode::kTodoFocus: {
        // 未完成数量大字显示，下面是最紧要的一条（今天到期的排最前）。
        TodoRow rows[kTodoRowsPerPage];
        const int n = todo_page_rows(s_data.todo, clock.today, 0, rows);
        put(v.left_caption, tr(Str::DashTodo));
        fmt(v.left_line2, sizeof(v.left_line2), tr(Str::DashTodoDoneFmt), todo_done_count(s_data.todo), s_data.todo.count);
        fmt(v.left_big, sizeof(v.left_big), "%d", todo_undone_count(s_data.todo));
        put(v.left_big_unit, tr(Str::DashFocusTodoUnit));
        if (n > 0 && rows[0].index >= 0) {
            char text[kTodoTextMaxBytes + 1];
            strlcpy(text, s_data.todo.items[rows[0].index].text, sizeof(text));
            dashboard_truncate_chars(text, rows[0].kind == TodoRowKind::kDueToday ? 9 : 10);
            fmt(v.left_line1, sizeof(v.left_line1), "%s%s", rows[0].kind == TodoRowKind::kDueToday ? "! " : "", text);
        }
        fill_countdown_chips(v, now_us);
        break;
    }
    case DashLeftMode::kDaysFocus: {
        int order[kDaysMaxItems];
        const int n = days_sorted_indices(s_data.days, clock.today, order);
        put(v.left_caption, tr(Str::DashDays));
        if (n > 0) {
            const DaysItem &item = s_data.days.items[order[0]];
            const int32_t left = days_remaining(item, clock.today);
            char name[40];
            dashboard_short_label(item.name, 6, name, sizeof(name));
            put(v.left_caption, name);
            fmt(v.left_big, sizeof(v.left_big), "%d", static_cast<int>(left > 0 ? left : 0));
            put(v.left_big_unit, tr(Str::DashFocusDaysUnit));
            fmt(v.left_line1, sizeof(v.left_line1), "%04u-%02u-%02u", static_cast<unsigned>(item.date / 10000),
                static_cast<unsigned>(item.date / 100 % 100), static_cast<unsigned>(item.date % 100));
            if (left <= 0) {
                put(v.left_line2, tr(Str::DashDaysToday));
            }
        }
        fill_countdown_chips(v, now_us);
        break;
    }
    case DashLeftMode::kNoAlarm:
        put(v.left_caption, tr(Str::DashNoAlarm));
        put(v.left_line1, tr(Str::DashNoAlarmHint));
        break;
    case DashLeftMode::kNoTime:
        put(v.left_caption, tr(Str::DashNoTime));
        put(v.left_line1, tr(Str::DashNoTimeHint));
        break;
    case DashLeftMode::kCountdownLast: {
        // 最短的那个倒计时放大显示。
        int64_t best = -1;
        int best_index = -1;
        for (int i = 0; i < s_countdowns.count; ++i) {
            const int64_t remaining = countdown_remaining_ms(s_countdowns.entries[i], now_us);
            if (remaining > 0 && (best < 0 || remaining < best)) {
                best = remaining;
                best_index = i;
            }
        }
        if (best_index >= 0) {
            char name[24];
            dashboard_short_label(s_countdowns.entries[best_index].label, 6, name, sizeof(name));
            fmt(v.left_caption, sizeof(v.left_caption), tr(Str::DashCountdownCap), name);
            dashboard_format_clock((best + 999) / 1000, v.left_big, sizeof(v.left_big));
            put(v.left_line1, tr(Str::DashCountdownSoon));
        }
        break;
    }
    case DashLeftMode::kAlert: {
        const int rank = s_alert.ranks[0];
        put(v.left_caption, tr(rank >= 5 ? Str::DashAlertRed : Str::DashAlertOrange));
        for (int i = 0; i < 2 && i < s_alert.count; ++i) {
            char title[kWeatherAlertTitleLen];
            strlcpy(title, s_alert.titles[i], sizeof(title));
            dashboard_truncate_chars(title, 11);
            put(v.alert_title[i], title);
        }
        if (s_alert.updated_at > 0) {
            struct tm t = {};
            localtime_r(&s_alert.updated_at, &t);
            fmt(v.alert_foot, sizeof(v.alert_foot), tr(Str::DashAlertUntil), t.tm_hour, t.tm_min);
        }
        break;
    }
    }
    if (plan.alert_strip && s_alert.count > 0) {
        char title[kWeatherAlertTitleLen];
        strlcpy(title, s_alert.titles[0], sizeof(title));
        dashboard_truncate_chars(title, 10);
        put(v.strip_text, title);
    }
    (void)clock;
}

void fill_weather(DashView &v)
{
    v.weather_valid = s_weather.temp[0] != '\0';
    put(v.city, s_weather.city);
    dashboard_truncate_chars(v.city, 3);
    put(v.wtext, s_weather.text);
    dashboard_truncate_chars(v.wtext, 4);
    put(v.wicon, weather_icon_text(s_weather.icon[0] ? s_weather.icon : "999"));
    if (v.weather_valid) {
        fmt(v.temp, sizeof(v.temp), "%s℃", s_weather.temp);
        if (s_weather.humidity[0]) {
            fmt(v.humidity, sizeof(v.humidity), "%s%%", s_weather.humidity);
        }
    }
    float temperature = 0;
    float humidity = 0;
    int temp_trend = 0;
    int humi_trend = 0;
    v.indoor_valid = get_local_sensor_snapshot(&temperature, &humidity, &temp_trend, &humi_trend);
    put(v.indoor_label, tr(Str::DashIndoor));
    if (v.indoor_valid) {
        fmt(v.indoor_temp, sizeof(v.indoor_temp), "%.1f℃", static_cast<double>(temperature));
        fmt(v.indoor_humidity, sizeof(v.indoor_humidity), "%.1f%%", static_cast<double>(humidity));
        v.indoor_trend = static_cast<int8_t>(temp_trend > 0 ? 1 : (temp_trend < 0 ? -1 : 0));
    }
}

void fill_mid(DashView &v, const DashPlan &plan, const DashboardData &d, const DashboardClock &clock)
{
    if (plan.bottom_world && clock.valid) {
        time_t now = static_cast<time_t>(clock.now);
        struct tm local = {};
        localtime_r(&now, &local);
        // 本地相对 UTC 的偏移：用本地墙上时间换算成“假 UTC”秒数再减去真实时间。
        const int64_t local_as_utc =
            static_cast<int64_t>(civil_days_from_date(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday)) * 86400 +
            local.tm_hour * 3600 + local.tm_min * 60 + local.tm_sec;
        const int ref_offset_min = static_cast<int>((local_as_utc - clock.now) / 60);
        for (int i = 0; i < kWorldClockSlots; ++i) {
            const WorldCity *city = world_city_by_id(d.config.world_ids[i]);
            if (!city) {
                continue;
            }
            const WorldLocalTime t = world_city_local_time(*city, clock.now, ref_offset_min);
            DashViewForecast &row = v.mid[v.mid_count++];
            put(row.label, tr(city->name));
            fmt(row.value, sizeof(row.value), "%02d:%02d", t.hour, t.minute);
            if (t.day_diff < 0) {
                put(row.text, tr(Str::DashYesterday));
            } else if (t.day_diff > 0) {
                put(row.text, tr(Str::DashPartTomorrow));
            } else if (t.hour < 6 || t.hour >= 22) {
                put(row.text, tr(Str::DashNight));
            }
        }
        return;
    }
    static const Str kLabels[] = {Str::DashToday, Str::DashTomorrow, Str::DashDayAfter};
    for (int i = 0; i < 3 && i < s_forecast.count; ++i) {
        const WeatherForecastDay &day = s_forecast.days[i];
        if (!day.valid) {
            continue;
        }
        DashViewForecast &row = v.mid[v.mid_count++];
        put(row.label, tr(kLabels[i]));
        put(row.text, day.text);
        dashboard_truncate_chars(row.text, 4);
        fmt(row.value, sizeof(row.value), "%s/%s", day.temp_min, day.temp_max);
    }
    (void)d;
}

void hide_object(lv_obj_t *obj)
{
    if (obj) {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }
}
// 隐藏页眉分隔线以下的所有旧版对象（天气/温湿度标签、图标、趋势箭头、分隔条）。
// 建页时对象可能尚未完成布局，按位置筛选会漏掉；所以每次刷新都再确认一遍，已隐藏的对象不会重绘。
void hide_legacy_objects()
{
    if (!s_canvas) {
        return;
    }
    lv_obj_t *screen = lv_obj_get_parent(s_canvas);
    const uint32_t count = screen ? lv_obj_get_child_cnt(screen) : 0;
    for (uint32_t i = 0; i < count; ++i) {
        lv_obj_t *child = lv_obj_get_child(screen, i);
        if (child && child != s_canvas && lv_obj_get_y(child) >= 54) {
            lv_obj_add_flag(child, LV_OBJ_FLAG_HIDDEN);
        }
    }
}
} // namespace

void invalidate_dashboard()
{
    s_force = true;
}

void dashboard_clear_refs()
{
    s_canvas = nullptr;
    s_has_last = false;
    s_force = true;
}

bool dashboard_active()
{
    return s_canvas != nullptr;
}

void dashboard_set_visible(bool visible)
{
    set_obj_visible(s_canvas, visible);
}

void build_dashboard_canvas(lv_obj_t *screen)
{
    if (!screen || s_canvas) {
        return;
    }
    if (!ensure_canvas_buffer(&s_buffer, kDashCanvasWidth, kDashCanvasHeight)) {
        return;
    }
    s_canvas = lv_canvas_create(screen);
    if (!s_canvas) {
        return;
    }
    configure_canvas_base(s_canvas, s_buffer, 0, 0, kDashCanvasWidth, kDashCanvasHeight);
    lv_canvas_fill_bg(s_canvas, lv_color_white(), LV_OPA_COVER);
    lv_obj_move_background(s_canvas);
    s_force = true;
    s_has_last = false;

    // 隐藏被取代的旧版面：日期/时间/秒、预警胶囊、状态动图、天气与温湿度面板、分隔线。
    ClockHeaderObjectRefs &header = mutable_clock_header_object_refs();
    hide_object(header.date_label);
    hide_object(header.alert_pill);
    ClockSurfaceObjectRefs &surface = mutable_clock_surface_object_refs();
    hide_object(surface.time_canvas);
    hide_object(surface.second_canvas);
    hide_object(surface.status_gif_canvas);
    hide_object(surface.second_progress_canvas);
    hide_object(surface.panel_separator_a);
    hide_object(surface.panel_separator_b);
    hide_legacy_objects();
}

bool update_dashboard(const struct tm &local, bool low_battery_mode, bool setup_portal_active)
{
    if (!s_canvas) {
        return false;
    }
    set_obj_visible(s_canvas, !setup_portal_active);
    if (setup_portal_active) {
        return false;
    }

    hide_legacy_objects();
    const DashboardClock clock = dashboard_clock_now();
    dashboard_state_maintain(clock);
    if (!low_battery_mode && dashboard_water_reminder_check(clock)) {
        request_settings_confirmation_chime();
    }
    dashboard_state_get(&s_data);
    get_weather_full_snapshot(&s_weather, &s_alert, &s_forecast, &s_air);
    alarm_list_snapshot(&s_alarms);
    int64_t now_us = 0;
    countdown_list_snapshot(&s_countdowns, &now_us);
    const DashNextAlarm next = dashboard_find_next_alarm(s_alarms, clock.weekday, clock.hour * 60 + clock.minute);

    // 决策输入。
    DashInput in;
    in.now = (low_battery_mode || !clock.valid) ? 0 : clock.now;
    in.time_valid = clock.valid;
    in.simple_mode = s_data.config.simple_mode;
    in.has_next_alarm = next.valid;
    in.next_alarm_minutes = next.minutes_until;
    in.todo_undone = todo_undone_count(s_data.todo);
    in.countdown_count = s_countdowns.count;
    int64_t shortest_ms = -1;
    for (int i = 0; i < s_countdowns.count; ++i) {
        const int64_t remaining = countdown_remaining_ms(s_countdowns.entries[i], now_us);
        if (remaining > 0 && (shortest_ms < 0 || remaining < shortest_ms)) {
            shortest_ms = remaining;
        }
    }
    in.shortest_countdown_sec = shortest_ms > 0 ? static_cast<int>((shortest_ms + 999) / 1000) : 0;
    if (s_alert.active && s_alert.count > 0) {
        in.alert = s_alert.ranks[0] >= kSevereRank ? DashAlertLevel::kSevere
                                                   : (s_alert.ranks[0] >= kMinorRank ? DashAlertLevel::kMinor : DashAlertLevel::kNone);
    }
    in.todo_pages = s_data.todo.count > 0 ? todo_page_count(s_data.todo) : 0;
    int days_order[kDaysMaxItems];
    const int days_n = days_sorted_indices(s_data.days, clock.today, days_order);
    in.days_pages = (days_n + kDashRowsPerPage - 1) / kDashRowsPerPage;
    in.note_visible = note_visible(s_data.notes[0], clock.now);
    in.note_unread = note_list_any_unread(s_data.notes, kNoteMaxCount, clock.now);
    in.note_pinned = note_pinned(s_data.notes[0], clock.now);
    in.news_enabled = s_data.config.news_enabled;
    dashboard_feed_snapshot(&s_feed);
    in.news_count = s_feed.news.count;
    in.quote_pages = (quote_row_count() + kDashRowsPerPage - 1) / kDashRowsPerPage;
    in.world_clock_enabled = true;

    const DashPlan plan = dashboard_decide(in);
    if (plan.right == DashRightMode::kNote && !in.note_pinned) {
        dashboard_note_mark_read();
    }

    memset(&s_view, 0, sizeof(s_view));
    s_view.show_cat = true; // memset 会把默认值清成 false，导致团子整个不画
    s_view.plan = plan;
    s_view.time_valid = clock.valid;
    if (clock.valid) {
        fmt(s_view.time, sizeof(s_view.time), "%02d:%02d", local.tm_hour, local.tm_min);
        fmt(s_view.date, sizeof(s_view.date), "%04d-%02d-%02d", local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
        put(s_view.weekday, tr(static_cast<Str>(static_cast<int>(Str::WeekdayLong0) + (local.tm_wday % 7))));
    } else {
        put(s_view.date, tr(Str::DatePlaceholder));
    }
    fill_left(s_view, plan, next, clock, now_us);

    if (plan.takeover) {
        if (plan.right == DashRightMode::kNote) {
            put(s_view.takeover_title, tr(Str::DashNote));
            put(s_view.takeover_text, s_data.notes[0].text);
        } else {
            fill_news(s_view, clock);
        }
    } else {
        switch (plan.right) {
        case DashRightMode::kTodo:
            fill_todo(s_view, s_data, clock, plan.right_page);
            break;
        case DashRightMode::kDays:
            fill_days(s_view, s_data, clock, plan.right_page);
            break;
        case DashRightMode::kQuotes:
            fill_quotes(s_view, clock, plan.right_page);
            break;
        default:
            fill_upcoming(s_view, clock, now_us);
            break;
        }
    }
    fill_weather(s_view);
    fill_mid(s_view, plan, s_data, clock);

    PetInput pet;
    pet.just_cared = clock.valid && s_data.water.last_log_epoch > 0 &&
                     clock.now - s_data.water.last_log_epoch < kPetCareHoldSec;
    pet.focusing = pomodoro_is_running();
    pet.thirsty = clock.valid && water_is_thirsty(s_data.water, clock.now, clock.hour);
    pet.indoor_valid = s_view.indoor_valid;
    float temperature = 0;
    float humidity = 0;
    int t1 = 0;
    int t2 = 0;
    if (get_local_sensor_snapshot(&temperature, &humidity, &t1, &t2)) {
        pet.indoor_temp_tenths = static_cast<int>(temperature * 10.0f);
    }
    pet.local_hour = clock.hour;
    pet.time_valid = clock.valid;
    s_view.mood = pet_mood(pet);
    s_view.pet_frame = static_cast<uint8_t>(clock.minute & 1);
    s_view.pet_kind = s_data.config.pet_kind;
    put(s_view.pet_name, s_data.config.pet_name[0] ? s_data.config.pet_name : tr(Str::DashPetName));
    s_view.cups = s_data.water.cups;
    s_view.cups_total = kWaterDailyCups;

    if (!s_force && s_has_last && memcmp(&s_view, &s_last_view, sizeof(s_view)) == 0) {
        return false;
    }
    dashboard_render(s_canvas, s_view);
    memcpy(&s_last_view, &s_view, sizeof(s_view));
    s_has_last = true;
    s_force = false;
    return true;
}

// ---------- 信息页 ----------
namespace {
template <size_t N>
void info_put(char (&dst)[N], const char *src)
{
    fmt(dst, N, "%s", src ? src : "");
}

void info_add_row(InfoColumn &col, const char *c0, const char *c1, const char *c2, uint8_t flags, const char *sub = nullptr)
{
    if (col.row_count >= kInfoMaxRows) {
        return;
    }
    InfoRow &r = col.rows[col.row_count++];
    info_put(r.c0, c0);
    info_put(r.c1, c1);
    info_put(r.c2, c2);
    info_put(r.sub, sub);
    r.flags = flags;
}

// 列表多于一屏时按时间自动换页（每 15 秒一页）；返回本页第一条的序号，并填页码。
int info_page_window(int total, int per_page, int64_t now, char (&page_text)[8])
{
    page_text[0] = '\0';
    if (total <= per_page) {
        return 0;
    }
    const int pages = (total + per_page - 1) / per_page;
    const int page = static_cast<int>((now / 15) % pages);
    fmt(page_text, sizeof(page_text), "%d/%d", page + 1, pages);
    return page * per_page;
}

void info_fill_todo_days(InfoView *out, const DashboardClock &clock)
{
    constexpr int kInfoListRows = 6;
    out->column_count = 2;
    InfoColumn &todo = out->col[0];
    info_put(todo.title, tr(Str::DashTodo));
    if (s_data.todo.count <= 0) {
        info_put(todo.hint, tr(Str::DashNoTodo));
    } else {
        fmt(todo.sub, sizeof(todo.sub), tr(Str::DashTodoDoneFmt), todo_done_count(s_data.todo), s_data.todo.count);
        // 先收集全部待办行，再按每屏 6 条开窗，多于一屏时自动换页。
        TodoRow all[kTodoMaxItems];
        int total = 0;
        const int pages = todo_page_count(s_data.todo);
        for (int page = 0; page < pages; ++page) {
            TodoRow rows[kTodoRowsPerPage];
            const int n = todo_page_rows(s_data.todo, clock.today, page, rows);
            for (int i = 0; i < n && total < kTodoMaxItems; ++i) {
                all[total++] = rows[i];
            }
        }
        const int first = info_page_window(total, kInfoListRows, clock.now, todo.page);
        for (int i = first; i < total && todo.row_count < kInfoListRows; ++i) {
            uint8_t flags = kInfoRowCheckbox;
            if (all[i].kind == TodoRowKind::kDueToday) {
                flags |= kInfoRowInverted;
            } else if (all[i].kind == TodoRowKind::kDone) {
                flags |= kInfoRowDone;
            }
            char text[kTodoTextMaxBytes + 1];
            strlcpy(text, s_data.todo.items[all[i].index].text, sizeof(text));
            dashboard_truncate_chars(text, 9);
            info_add_row(todo, text, "", "", flags);
        }
    }
    InfoColumn &days = out->col[1];
    info_put(days.title, tr(Str::DashDays));
    int order[kDaysMaxItems];
    const int n = days_sorted_indices(s_data.days, clock.today, order);
    if (n <= 0) {
        info_put(days.hint, tr(Str::DashDaysNone));
    }
    const int days_first = info_page_window(n, kInfoListRows, clock.now, days.page);
    for (int i = days_first; i < n && days.row_count < kInfoListRows; ++i) {
        const DaysItem &item = s_data.days.items[order[i]];
        const int32_t left = days_remaining(item, clock.today);
        char value[16];
        if (left <= 0) {
            info_put(value, tr(Str::DashDaysToday));
        } else {
            fmt(value, sizeof(value), tr(Str::DashDaysFmt), static_cast<int>(left));
        }
        info_add_row(days, item.name, value, "", kInfoRowBold);
    }
}

void info_fill_quotes(InfoView *out, const DashboardClock &clock)
{
    out->column_count = 2;
    if (s_feed.quotes_ok_at == 0) {
        info_put(out->col[0].hint, tr(Str::DashNoQuotes));
        return;
    }
    time_t newest = 0;
    for (int i = 0; i < s_feed.config.count; ++i) {
        if (s_feed.quote_valid[i] && s_feed.quotes[i].market_time > newest) {
            newest = static_cast<time_t>(s_feed.quotes[i].market_time);
        }
    }
    const time_t now = static_cast<time_t>(clock.now);
    if (market_quotes_stale(now, s_feed.quotes_ok_at)) {
        info_put(out->meta, tr(Str::DashQuotesStale));
    } else if (newest > 0 && now - newest > kMarketIdleAfterSec) {
        info_put(out->meta, tr(Str::DashQuotesClosed));
    } else {
        age_text(out->meta, sizeof(out->meta), now, s_feed.quotes_ok_at);
    }
    int seen = 0;
    for (int i = 0; i < s_feed.config.count && seen < 2 * kDashRowsPerPage; ++i) {
        if (!s_feed.quote_valid[i]) {
            continue;
        }
        char price[24];
        char change[24];
        market_format_price(s_feed.quotes[i].price, price, sizeof(price));
        market_format_change(s_feed.quotes[i].change_pct, change, sizeof(change));
        const char *unsigned_change = (change[0] == '+' || change[0] == '-') ? change + 1 : change;
        uint8_t flags = 0;
        if (s_feed.quotes[i].change_pct > 0.0) {
            flags = kInfoRowUp;
        } else if (s_feed.quotes[i].change_pct < 0.0) {
            flags = kInfoRowDown;
        }
        info_add_row(out->col[seen / kDashRowsPerPage], quote_name(s_feed.config.entries[i]), price, unsigned_change, flags,
                     quote_session_text(s_feed.config.entries[i], s_feed.quotes[i], now));
        ++seen;
    }
}

void info_fill_news(InfoView *out, const DashboardClock &clock)
{
    out->column_count = 1;
    InfoColumn &col = out->col[0];
    if (s_feed.news.count <= 0) {
        info_put(col.hint, tr(Str::InfoNoNews));
        return;
    }
    // 有摘要时每屏 4 条；整批都没有摘要（如 Yahoo!）时每屏 5 条，行更紧凑。
    bool any_summary = false;
    for (int i = 0; i < s_feed.news.count; ++i) {
        any_summary = any_summary || s_feed.news.summaries[i][0] != '\0';
    }
    const int kPerScreen = any_summary ? 4 : 5;
    const int groups = (s_feed.news.count + kPerScreen - 1) / kPerScreen;
    const int group = groups > 1 ? static_cast<int>((clock.now / 15) % groups) : 0; // 多于 4 条时每 15 秒换一组
    char age[16];
    age_text(age, sizeof(age), static_cast<time_t>(clock.now), s_feed.news_ok_at);
    const int first = group * kPerScreen;
    int last = first + kPerScreen;
    if (last > s_feed.news.count) {
        last = s_feed.news.count;
    }
    fmt(out->meta, sizeof(out->meta), "%d-%d/%d %s", first + 1, last, s_feed.news.count, age);
    for (int i = first; i < last; ++i) {
        info_add_row(col, s_feed.news.items[i], "", "", kInfoRowBold, s_feed.news.summaries[i]);
    }
}

void info_fill_note_alarms(InfoView *out, const DashboardClock &clock)
{
    out->column_count = 2;
    InfoColumn &note = out->col[0];
    info_put(note.title, tr(Str::DashNote));
    const int total = note_list_visible_count(s_data.notes, kNoteMaxCount, clock.now);
    if (total > 0) {
        // 每页 2 条，多于 2 条时每 15 秒自动换页。
        const int first = info_page_window(total, kInfoNotesPerPage, clock.now, note.page);
        int seen = 0;
        for (int i = 0; i < kNoteMaxCount && note.text_count < kInfoNotesPerPage; ++i) {
            if (!note_visible(s_data.notes[i], clock.now)) {
                continue;
            }
            if (seen++ >= first) {
                info_put(note.texts[note.text_count++], s_data.notes[i].text);
            }
        }
    } else {
        info_put(note.hint, tr(Str::InfoNoNote));
        info_put(note.hint2, tr(Str::InfoNoNoteHint));
    }
    InfoColumn &alarms = out->col[1];
    info_put(alarms.title, tr(Str::DashUpcoming));
    int64_t now_us = 0;
    alarm_list_snapshot(&s_alarms);
    countdown_list_snapshot(&s_countdowns, &now_us);
    DashUpcoming list[kInfoMaxRows];
    const int n = dashboard_upcoming(s_alarms, s_countdowns, now_us, clock.weekday, clock.hour * 60 + clock.minute, list, kInfoMaxRows);
    if (n == 0) {
        info_put(alarms.hint, tr(Str::DashNoAlarmHint));
    }
    const int up_first = info_page_window(n, 6, clock.now, alarms.page);
    for (int i = up_first; i < n && alarms.row_count < 6; ++i) {
        char name[40];
        char value[24];
        upcoming_texts(list[i], name, sizeof(name), value, sizeof(value));
        info_add_row(alarms, name, value, "", 0);
    }
}
} // namespace

void dashboard_info_fill(int screen, const struct tm &local, InfoView *out)
{
    if (!out) {
        return;
    }
    (void)local;
    memset(out, 0, sizeof(*out));
    out->screen = screen;
    const DashboardClock clock = dashboard_clock_now();
    dashboard_state_maintain(clock);
    dashboard_state_get(&s_data);
    dashboard_feed_snapshot(&s_feed);
    switch (screen) {
    case 1:
        info_fill_quotes(out, clock);
        info_put(out->col[0].title, tr(Str::DashQuotes));
        break;
    case 2:
        info_fill_news(out, clock);
        info_put(out->col[0].title, tr(Str::DashNews));
        break;
    case 3:
        info_fill_note_alarms(out, clock);
        break;
    default:
        info_fill_todo_days(out, clock);
        break;
    }
}
