// 声明日本气象厅（JMA）预报和警报 JSON 的转换接口。
#pragma once

#include "weather_types.h"

#include "cJSON.h"
#include "i18n.h"

#include <stddef.h>

// JMA 天气代码（如 "201"）-> 项目天气字体使用的 QWeather 图标代码 / 天气文案。
const char *jma_icon_code(int jma_code);
Str jma_weather_text_id(int jma_code);

// 用 JMA 的天气代码覆盖已有预报里同一天的天气文案和图标（日期按 YYYY-MM-DD 对齐）。
// 今天的代码同时写入 weather 的 text/icon（夜间只区分晴/多云）。
// area_code 输出本次采用的预报区（class10）代码，供警报匹配。返回覆盖的天数。
int jma_apply_forecast_overlay(const cJSON *root,
                               WeatherData *weather,
                               WeatherForecastData *forecast,
                               bool is_day,
                               char *area_code,
                               size_t area_code_len);

// 从警报 JSON 取指定预报区（class10）当前有效的警报/注意报，已解除的忽略。返回条数。
int jma_parse_warnings(const cJSON *root, const char *area_code, WeatherAlertData *alert);

// 警报 JSON 的大头是市区町村级（areaTypes 的第二个元素起）。这里只保留第一个元素（预报区级），
// 就地改写缓冲区为 {"areaTypes":[...]}，让解析占用的堆保持很小。找不到结构时保持原样并返回 false。
bool jma_trim_warning_json(char *json);
