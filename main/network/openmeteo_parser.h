// 声明 Open-Meteo（无需 API 密钥）的地理编码、实时+每日预报和空气质量 JSON 转换接口。
#pragma once

#include "weather_types.h"

#include "cJSON.h"
#include "i18n.h"

#include <stddef.h>

// 地理编码：取 results[0] 的名称和经纬度（纬度/经度保留 4 位小数）。
bool openmeteo_parse_geocoding(const cJSON *root,
                               char *name,
                               size_t name_len,
                               char *lat,
                               size_t lat_len,
                               char *lon,
                               size_t lon_len);

// 实时天气写入 weather 的 text/icon/temp/humidity（不改城市和坐标），每日预报写入 forecast 并生成建议。
// 文案按当前界面语言生成。实时和每日数据都齐全才返回 true。
bool openmeteo_parse_forecast(const cJSON *root, WeatherData *weather, WeatherForecastData *forecast);

// 空气质量使用美国 AQI。
bool openmeteo_parse_air(const cJSON *root, WeatherAirData *air);

// WMO 天气代码 -> 项目天气字体使用的 QWeather 图标代码；夜间只区分晴/多云。
const char *openmeteo_icon_code(int wmo_code, bool is_day);
Str openmeteo_weather_text_id(int wmo_code);
// 风速（m/s）-> 蒲福风级。
int openmeteo_beaufort_from_ms(double speed_ms);
// 风向角（风的来向，度）-> 八方位文案。
Str openmeteo_wind_dir_id(double degrees);
Str openmeteo_air_category_id(int us_aqi);
// 纬度/经度文本只允许数字、符号和小数点，避免拼进 URL 时被注入额外参数。
bool openmeteo_coordinate_text_valid(const char *text);
