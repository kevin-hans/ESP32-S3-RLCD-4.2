// 将 JMA 预报/警报 JSON 转换为项目通用的天气数据结构。
#include "jma_parser.h"

#include <initializer_list>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {
constexpr int kRankSpecial = 5;
constexpr int kRankWarning = 4;
constexpr int kRankAdvisory = 3;

bool code_in(int code, std::initializer_list<int> list)
{
    for (int item : list) {
        if (item == code) {
            return true;
        }
    }
    return false;
}

enum class Kind { kClear, kPartlyCloudy, kCloudy, kRain, kHeavyRain, kStormRain, kSleet, kSnow, kHeavySnow, kSnowShowers, kShowers, kThunder };

Kind classify(int code)
{
    const int family = code / 100;
    switch (family) {
    case 1:
        if (code == 100) {
            return Kind::kClear;
        }
        if (code_in(code, {101, 110, 111, 130, 131, 132})) {
            return Kind::kPartlyCloudy;
        }
        if (code_in(code, {102, 103, 108, 112, 113, 114, 119, 120, 121, 122, 123, 125, 126, 127, 128, 140})) {
            return Kind::kShowers;
        }
        if (code_in(code, {104, 105, 106, 107, 115, 116, 117, 118, 124, 160, 170, 181})) {
            return Kind::kSnowShowers;
        }
        return Kind::kPartlyCloudy;
    case 2:
        if (code == 200) {
            return Kind::kCloudy;
        }
        if (code_in(code, {201, 210, 211})) {
            return Kind::kPartlyCloudy;
        }
        if (code_in(code, {202, 212, 218, 219, 220, 221, 222, 224, 225, 226})) {
            return Kind::kShowers;
        }
        if (code_in(code, {203, 213, 214})) {
            return Kind::kRain;
        }
        if (code_in(code, {204, 215, 228, 229, 230, 231})) {
            return Kind::kSnowShowers;
        }
        if (code_in(code, {205, 216, 217})) {
            return Kind::kSnow;
        }
        return Kind::kCloudy;
    case 3:
        if (code == 306) {
            return Kind::kHeavyRain;
        }
        if (code == 308) {
            return Kind::kStormRain;
        }
        if (code == 350) {
            return Kind::kThunder;
        }
        if (code_in(code, {303, 304, 309, 314, 315, 316, 317, 321, 322, 340, 361, 371})) {
            return Kind::kSleet;
        }
        return Kind::kRain;
    case 4:
        if (code_in(code, {405, 406, 407})) {
            return Kind::kHeavySnow;
        }
        if (code == 450) {
            return Kind::kThunder;
        }
        if (code_in(code, {403, 409, 414, 421, 422, 423, 425, 426, 427})) {
            return Kind::kSleet;
        }
        return Kind::kSnow;
    default:
        return Kind::kCloudy;
    }
}

const cJSON *object_item(const cJSON *obj, const char *name)
{
    return cJSON_IsObject(obj) ? cJSON_GetObjectItemCaseSensitive(obj, name) : nullptr;
}

const char *string_value(const cJSON *item)
{
    return cJSON_IsString(item) ? item->valuestring : nullptr;
}

// 一个预报区的“按日期的天气代码”：把 timeDefines 的日期和 weatherCodes 配对。
struct DayCode {
    char date[11];
    int code;
};

void set_day_text_icon(WeatherForecastDay *day, int code)
{
    strlcpy(day->text, tr(jma_weather_text_id(code)), sizeof(day->text));
    strlcpy(day->icon, jma_icon_code(code), sizeof(day->icon));
}

// 读取时间序列中第一个带 weatherCodes 的预报区。area_code 非空且为输出参数时写入该区代码。
const cJSON *first_area_with_codes(const cJSON *time_series, char *area_code, size_t area_code_len)
{
    const cJSON *areas = object_item(time_series, "areas");
    const cJSON *first = cJSON_IsArray(areas) ? cJSON_GetArrayItem(areas, 0) : nullptr;
    if (!cJSON_IsObject(first) || !cJSON_IsArray(object_item(first, "weatherCodes"))) {
        return nullptr;
    }
    if (area_code && area_code_len > 0 && area_code[0] == '\0') {
        const char *code = string_value(object_item(object_item(first, "area"), "code"));
        strlcpy(area_code, code ? code : "", area_code_len);
    }
    return first;
}

int overlay_series(const cJSON *time_series, const cJSON *area, WeatherForecastData *forecast, bool *covered)
{
    const cJSON *times = object_item(time_series, "timeDefines");
    const cJSON *codes = object_item(area, "weatherCodes");
    if (!cJSON_IsArray(times) || !cJSON_IsArray(codes)) {
        return 0;
    }
    int applied = 0;
    const int count = cJSON_GetArraySize(codes) < cJSON_GetArraySize(times) ? cJSON_GetArraySize(codes)
                                                                              : cJSON_GetArraySize(times);
    for (int i = 0; i < count; ++i) {
        const char *time_text = string_value(cJSON_GetArrayItem(times, i));
        const char *code_text = string_value(cJSON_GetArrayItem(codes, i));
        if (!time_text || !code_text || strlen(time_text) < 10 || code_text[0] == '\0') {
            continue;
        }
        const int code = atoi(code_text);
        if (code <= 0) {
            continue;
        }
        for (int d = 0; d < forecast->count; ++d) {
            if (!covered[d] && strncmp(forecast->days[d].date, time_text, 10) == 0) {
                set_day_text_icon(&forecast->days[d], code);
                covered[d] = true;
                ++applied;
                break;
            }
        }
    }
    return applied;
}

void night_icon(char *icon, size_t icon_len)
{
    if (strcmp(icon, "100") == 0) {
        strlcpy(icon, "150", icon_len);
    } else if (strcmp(icon, "101") == 0) {
        strlcpy(icon, "151", icon_len);
    }
}

void add_title(WeatherAlertData *alert, const char *title, int rank)
{
    for (int i = 0; i < alert->count; ++i) {
        if (strcmp(alert->titles[i], title) == 0) {
            return; // 同名只保留一条
        }
    }
    int insert_at = alert->count;
    for (int i = 0; i < alert->count; ++i) {
        if (rank > alert->ranks[i]) {
            insert_at = i;
            break;
        }
    }
    if (alert->count < kMaxWeatherAlerts) {
        ++alert->count;
    } else if (insert_at >= kMaxWeatherAlerts) {
        return;
    }
    for (int i = alert->count - 1; i > insert_at; --i) {
        strlcpy(alert->titles[i], alert->titles[i - 1], sizeof(alert->titles[i]));
        alert->ranks[i] = alert->ranks[i - 1];
    }
    strlcpy(alert->titles[insert_at], title, sizeof(alert->titles[insert_at]));
    alert->ranks[insert_at] = rank;
    alert->active = true;
}

struct WarningKind {
    int code;
    int rank;
    Str stem; // 特别警报用 JmaSpecialWarning 整体显示
};

bool warning_kind(int code, WarningKind *out)
{
    switch (code) {
    case 32: case 33: case 35: case 36: case 37: case 38:
        *out = {code, kRankSpecial, Str::JmaSpecialWarning};
        return true;
    case 2: *out = {code, kRankWarning, Str::JmaStormSnow}; return true;
    case 3: *out = {code, kRankWarning, Str::JmaHeavyRain}; return true;
    case 4: *out = {code, kRankWarning, Str::JmaFlood}; return true;
    case 5: *out = {code, kRankWarning, Str::JmaStorm}; return true;
    case 6: *out = {code, kRankWarning, Str::JmaHeavySnow}; return true;
    case 7: *out = {code, kRankWarning, Str::JmaWaves}; return true;
    case 8: *out = {code, kRankWarning, Str::JmaStormSurge}; return true;
    case 10: *out = {code, kRankAdvisory, Str::JmaHeavyRain}; return true;
    case 12: *out = {code, kRankAdvisory, Str::JmaHeavySnow}; return true;
    case 13: *out = {code, kRankAdvisory, Str::JmaWindSnow}; return true;
    case 14: *out = {code, kRankAdvisory, Str::JmaThunder}; return true;
    case 15: *out = {code, kRankAdvisory, Str::JmaStrongWind}; return true;
    case 16: *out = {code, kRankAdvisory, Str::JmaWaves}; return true;
    case 17: *out = {code, kRankAdvisory, Str::JmaSnowMelt}; return true;
    case 18: *out = {code, kRankAdvisory, Str::JmaFlood}; return true;
    case 19: *out = {code, kRankAdvisory, Str::JmaStormSurge}; return true;
    case 20: *out = {code, kRankAdvisory, Str::JmaDenseFog}; return true;
    case 21: *out = {code, kRankAdvisory, Str::JmaDry}; return true;
    case 22: *out = {code, kRankAdvisory, Str::JmaAvalanche}; return true;
    case 23: *out = {code, kRankAdvisory, Str::JmaLowTemp}; return true;
    case 24: *out = {code, kRankAdvisory, Str::JmaFrost}; return true;
    case 25: *out = {code, kRankAdvisory, Str::JmaIcing}; return true;
    case 26: *out = {code, kRankAdvisory, Str::JmaSnowAccretion}; return true;
    default:
        return false;
    }
}
} // namespace

const char *jma_icon_code(int jma_code)
{
    switch (classify(jma_code)) {
    case Kind::kClear: return "100";
    case Kind::kPartlyCloudy: return "101";
    case Kind::kCloudy: return "104";
    case Kind::kShowers: return "300";
    case Kind::kRain: return "305";
    case Kind::kHeavyRain: return "307";
    case Kind::kStormRain: return "310";
    case Kind::kSleet: return "404";
    case Kind::kSnowShowers: return "407";
    case Kind::kSnow: return "401";
    case Kind::kHeavySnow: return "402";
    case Kind::kThunder: return "302";
    }
    return "999";
}

Str jma_weather_text_id(int jma_code)
{
    switch (classify(jma_code)) {
    case Kind::kClear: return Str::WmoClear;
    case Kind::kPartlyCloudy: return Str::WmoPartlyCloudy;
    case Kind::kCloudy: return Str::WmoOvercast;
    case Kind::kShowers: return Str::WmoShowers;
    case Kind::kRain: return Str::WmoRain;
    case Kind::kHeavyRain: return Str::WmoHeavyRain;
    case Kind::kStormRain: return Str::WmoViolentShowers;
    case Kind::kSleet: return Str::WmoSleet;
    case Kind::kSnowShowers: return Str::WmoSnowShowers;
    case Kind::kSnow: return Str::WmoSnow;
    case Kind::kHeavySnow: return Str::WmoHeavySnow;
    case Kind::kThunder: return Str::WmoThunderstorm;
    }
    return Str::WmoOvercast;
}

int jma_apply_forecast_overlay(const cJSON *root,
                               WeatherData *weather,
                               WeatherForecastData *forecast,
                               bool is_day,
                               char *area_code,
                               size_t area_code_len)
{
    if (!cJSON_IsArray(root) || !forecast || !weather || forecast->count <= 0) {
        return 0;
    }
    if (area_code && area_code_len > 0) {
        area_code[0] = '\0';
    }
    bool covered[kWeatherForecastDays] = {};
    int applied = 0;
    // 先用短期预报（今天起 3 天），再用一周预报补后面的日期；同一天只覆盖一次。
    const int blocks = cJSON_GetArraySize(root);
    for (int b = 0; b < blocks; ++b) {
        const cJSON *series_list = object_item(cJSON_GetArrayItem(root, b), "timeSeries");
        const cJSON *series = cJSON_IsArray(series_list) ? cJSON_GetArrayItem(series_list, 0) : nullptr;
        const cJSON *area = first_area_with_codes(series, b == 0 ? area_code : nullptr, area_code_len);
        if (area) {
            applied += overlay_series(series, area, forecast, covered);
        }
    }
    if (applied > 0 && covered[0]) {
        // 今天的天气同步到“当前天气”，保证图标和文案与预报列表一致。
        strlcpy(weather->text, forecast->days[0].text, sizeof(weather->text));
        strlcpy(weather->icon, forecast->days[0].icon, sizeof(weather->icon));
        if (!is_day) {
            night_icon(weather->icon, sizeof(weather->icon));
        }
    }
    return applied;
}

int jma_parse_warnings(const cJSON *root, const char *area_code, WeatherAlertData *alert)
{
    if (!alert) {
        return 0;
    }
    *alert = WeatherAlertData{};
    const cJSON *area_types = object_item(root, "areaTypes");
    if (!cJSON_IsArray(area_types) || !area_code || area_code[0] == '\0') {
        return 0;
    }
    const cJSON *type = nullptr;
    cJSON_ArrayForEach(type, area_types)
    {
        const cJSON *areas = object_item(type, "areas");
        const cJSON *area = nullptr;
        cJSON_ArrayForEach(area, areas)
        {
            const char *code = string_value(object_item(area, "code"));
            if (!code || strcmp(code, area_code) != 0) {
                continue;
            }
            const cJSON *warnings = object_item(area, "warnings");
            const cJSON *warning = nullptr;
            cJSON_ArrayForEach(warning, warnings)
            {
                const char *warning_code = string_value(object_item(warning, "code"));
                const char *status = string_value(object_item(warning, "status"));
                WarningKind kind = {};
                if (!warning_code || !warning_kind(atoi(warning_code), &kind) ||
                    (status && strcmp(status, "解除") == 0)) {
                    continue;
                }
                char title[kWeatherAlertTitleLen];
                if (kind.rank == kRankSpecial) {
                    strlcpy(title, tr(kind.stem), sizeof(title));
                } else {
                    snprintf(title,
                             sizeof(title),
                             "%s%s",
                             tr(kind.stem),
                             tr(kind.rank == kRankWarning ? Str::JmaSuffixWarning : Str::JmaSuffixAdvisory));
                }
                add_title(alert, title, kind.rank);
            }
            if (alert->active) {
                time(&alert->updated_at);
            }
            return alert->count;
        }
    }
    return 0;
}

bool jma_trim_warning_json(char *json)
{
    static const char kKey[] = "\"areaTypes\"";
    static const char kPrefix[] = "{\"areaTypes\":[";
    constexpr size_t kPrefixLen = sizeof(kPrefix) - 1;
    if (!json) {
        return false;
    }
    const char *key = strstr(json, kKey);
    if (!key) {
        return false;
    }
    const char *p = key + sizeof(kKey) - 1;
    while (*p == ' ' || *p == ':' || *p == '\n') {
        ++p;
    }
    if (*p != '[') {
        return false;
    }
    ++p;
    while (*p == ' ' || *p == '\n') {
        ++p;
    }
    if (*p != '{') {
        return false;
    }
    const char *start = p;
    int depth = 0;
    bool in_string = false;
    for (; *p; ++p) {
        const char c = *p;
        if (in_string) {
            if (c == '\\' && p[1]) {
                ++p;
            } else if (c == '"') {
                in_string = false;
            }
        } else if (c == '"') {
            in_string = true;
        } else if (c == '{' || c == '[') {
            ++depth;
        } else if (c == '}' || c == ']') {
            if (--depth == 0) {
                ++p;
                break;
            }
        }
    }
    if (depth != 0 || start < json + kPrefixLen) {
        return false;
    }
    const size_t len = static_cast<size_t>(p - start);
    memmove(json + kPrefixLen, start, len);
    memcpy(json, kPrefix, kPrefixLen);
    json[kPrefixLen + len] = ']';
    json[kPrefixLen + len + 1] = '}';
    json[kPrefixLen + len + 2] = '\0';
    return true;
}
