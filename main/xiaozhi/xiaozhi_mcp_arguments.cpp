// 实现小智 MCP 工具参数的类型、范围和文本边界校验。
#include "xiaozhi_mcp_arguments.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
constexpr const char *kJsonFieldAction = "action";
constexpr const char *kJsonFieldDurationSeconds = "duration_seconds";
constexpr const char *kPomodoroActionStart = "start";
constexpr const char *kPomodoroActionCancel = "cancel";
constexpr const char *kPomodoroActionStatus = "status";
constexpr int kHoursPerDay = 24;
constexpr int kMinutesPerHour = 60;
constexpr uint32_t kMaxCountdownSeconds = 7U * 24U * 60U * 60U;
constexpr uint32_t kDefaultPomodoroSeconds = 25U * 60U;
constexpr uint32_t kMaxPomodoroSeconds = 99U * 60U + 59U;
// 与 alarm_model.h 的星期掩码一致（此文件保持与固件头文件解耦，便于主机测试）。
constexpr uint8_t kRepeatOnce = 0;
constexpr uint8_t kRepeatDaily = 0x7F;
constexpr uint8_t kRepeatWeekdays = 0x3E;
constexpr uint8_t kRepeatWeekends = 0x41;

bool json_integer_in_range(const cJSON *object,
                           const char *name,
                           int minimum,
                           int maximum,
                           int *value)
{
    if (!object || !name || !cJSON_IsObject(object)) {
        return false;
    }
    const cJSON *item = cJSON_GetObjectItem(object, name);
    if (!item || !cJSON_IsNumber(item) || !std::isfinite(item->valuedouble) ||
        item->valuedouble != static_cast<double>(item->valueint) ||
        item->valueint < minimum || item->valueint > maximum) {
        return false;
    }
    if (value) {
        *value = item->valueint;
    }
    return true;
}

void copy_optional_label(const cJSON *arguments, char *label, size_t label_len)
{
    if (!label || label_len == 0) {
        return;
    }
    label[0] = '\0';
    if (!arguments || !cJSON_IsObject(arguments)) {
        return;
    }
    const cJSON *item = cJSON_GetObjectItem(arguments, "label");
    if (!item || !cJSON_IsString(item) || !item->valuestring) {
        return;
    }
    const size_t source_len = std::strlen(item->valuestring);
    const size_t copy_len = std::min(source_len, label_len - 1);
    std::memcpy(label, item->valuestring, copy_len);
    label[copy_len] = '\0';
}

// repeat: once | daily | weekdays | weekends | custom；custom 或只给 days 时由 days 决定。
// days 取 1..7，1=周一 … 7=周日。掩码 bit0=周日，与 tm_wday 一致。
bool parse_repeat(const cJSON *arguments, uint8_t *mask)
{
    if (!arguments || !cJSON_IsObject(arguments)) {
        return false;
    }
    const cJSON *repeat = cJSON_GetObjectItem(arguments, "repeat");
    const cJSON *days = cJSON_GetObjectItem(arguments, "days");
    if ((repeat && (!cJSON_IsString(repeat) || !repeat->valuestring)) ||
        (days && !cJSON_IsArray(days))) {
        return false;
    }
    const char *mode = repeat ? repeat->valuestring : (days ? "custom" : "once");
    uint8_t fixed = 0;
    bool custom = false;
    if (std::strcmp(mode, "once") == 0) {
        fixed = kRepeatOnce;
    } else if (std::strcmp(mode, "daily") == 0) {
        fixed = kRepeatDaily;
    } else if (std::strcmp(mode, "weekdays") == 0) {
        fixed = kRepeatWeekdays;
    } else if (std::strcmp(mode, "weekends") == 0) {
        fixed = kRepeatWeekends;
    } else if (std::strcmp(mode, "custom") == 0) {
        custom = true;
    } else {
        return false;
    }
    if (!custom) {
        if (days) {
            return false; // 预设规则与 days 同时出现会产生歧义
        }
        *mask = fixed;
        return true;
    }
    if (!days || cJSON_GetArraySize(days) == 0 || cJSON_GetArraySize(days) > 14) {
        return false;
    }
    uint8_t result = 0;
    const cJSON *day = nullptr;
    cJSON_ArrayForEach(day, days)
    {
        if (!cJSON_IsNumber(day) || !std::isfinite(day->valuedouble) ||
            day->valuedouble != static_cast<double>(day->valueint) || day->valueint < 1 ||
            day->valueint > 7) {
            return false;
        }
        result |= static_cast<uint8_t>(1U << (day->valueint % 7)); // 7(周日) -> bit0
    }
    *mask = result;
    return true;
}
} // namespace

namespace xiaozhi_mcp_arguments {
bool parse_target(const cJSON *arguments, XiaozhiMcpTargetRequest *request)
{
    if (!request || !arguments || !cJSON_IsObject(arguments)) {
        return false;
    }
    const cJSON *all = cJSON_GetObjectItem(arguments, "all");
    const bool has_id = cJSON_GetObjectItem(arguments, "id") != nullptr;
    if (all && !cJSON_IsBool(all)) {
        return false;
    }
    XiaozhiMcpTargetRequest parsed = {};
    parsed.all = cJSON_IsTrue(all);
    if (parsed.all == has_id) { // 必须恰好指定其一
        return false;
    }
    if (has_id) {
        int id = 0;
        if (!json_integer_in_range(arguments, "id", 1, 255, &id)) {
            return false;
        }
        parsed.id = static_cast<uint8_t>(id);
    }
    *request = parsed;
    return true;
}

bool parse_volume(const cJSON *arguments, int *volume)
{
    return volume && json_integer_in_range(arguments, "volume", 0, 100, volume);
}

bool parse_alarm(const cJSON *arguments, XiaozhiMcpAlarmRequest *request)
{
    if (!request) {
        return false;
    }
    XiaozhiMcpAlarmRequest parsed = {};
    if (!json_integer_in_range(arguments, "hour", 0, kHoursPerDay - 1, &parsed.hour) ||
        !json_integer_in_range(arguments, "minute", 0, kMinutesPerHour - 1, &parsed.minute) ||
        !parse_repeat(arguments, &parsed.repeat_mask)) {
        return false;
    }
    copy_optional_label(arguments, parsed.label, sizeof(parsed.label));
    *request = parsed;
    return true;
}

bool parse_countdown(const cJSON *arguments, XiaozhiMcpCountdownRequest *request)
{
    if (!request) {
        return false;
    }
    int seconds = 0;
    if (!json_integer_in_range(arguments,
                               kJsonFieldDurationSeconds,
                               1,
                               static_cast<int>(kMaxCountdownSeconds),
                               &seconds)) {
        return false;
    }
    XiaozhiMcpCountdownRequest parsed = {};
    parsed.duration_seconds = static_cast<uint32_t>(seconds);
    copy_optional_label(arguments, parsed.label, sizeof(parsed.label));
    *request = parsed;
    return true;
}

bool parse_pomodoro(const cJSON *arguments, XiaozhiMcpPomodoroRequest *request)
{
    if (!request || !arguments || !cJSON_IsObject(arguments)) {
        return false;
    }
    const cJSON *action = cJSON_GetObjectItem(arguments, kJsonFieldAction);
    const cJSON *duration = cJSON_GetObjectItem(arguments, kJsonFieldDurationSeconds);
    if (!action || !cJSON_IsString(action) || !action->valuestring ||
        (duration && !cJSON_IsNumber(duration))) {
        return false;
    }

    XiaozhiMcpPomodoroRequest parsed = {};
    if (std::strcmp(action->valuestring, kPomodoroActionStart) == 0) {
        parsed.action = kXiaozhiMcpPomodoroStart;
        parsed.has_duration_seconds = duration != nullptr;
        parsed.duration_seconds = parsed.has_duration_seconds
                                      ? static_cast<uint32_t>(duration->valueint)
                                      : kDefaultPomodoroSeconds;
        if (parsed.duration_seconds == 0 || parsed.duration_seconds > kMaxPomodoroSeconds ||
            (duration && duration->valuedouble != duration->valueint)) {
            return false;
        }
    } else if (std::strcmp(action->valuestring, kPomodoroActionCancel) == 0) {
        if (duration) {
            return false;
        }
        parsed.action = kXiaozhiMcpPomodoroCancel;
    } else if (std::strcmp(action->valuestring, kPomodoroActionStatus) == 0) {
        if (duration) {
            return false;
        }
        parsed.action = kXiaozhiMcpPomodoroStatus;
    } else {
        return false;
    }
    *request = parsed;
    return true;
}

bool parse_weather_city(const cJSON *arguments, XiaozhiMcpWeatherCityRequest *request)
{
    if (!request || !arguments || !cJSON_IsObject(arguments)) {
        return false;
    }
    const cJSON *city = cJSON_GetObjectItem(arguments, "city");
    if (!city || !cJSON_IsString(city) || !city->valuestring || city->valuestring[0] == '\0' ||
        std::strlen(city->valuestring) >= sizeof(request->city)) {
        return false;
    }
    XiaozhiMcpWeatherCityRequest parsed = {};
    const size_t city_len = std::strlen(city->valuestring);
    std::memcpy(parsed.city, city->valuestring, city_len + 1);
    *request = parsed;
    return true;
}
} // namespace xiaozhi_mcp_arguments
