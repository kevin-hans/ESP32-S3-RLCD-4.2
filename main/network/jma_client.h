// 声明日本气象厅（JMA）官方预报与警报请求接口（无需密钥，仅覆盖日本）。
#pragma once

#include "weather_types.h"

// 用 JMA 官方预报的天气文案/图标覆盖已有预报，并写出采用的预报区代码；返回覆盖的天数。
int jma_fetch_forecast_overlay(const char *office_code,
                               WeatherData *weather,
                               WeatherForecastData *forecast,
                               char *area_code,
                               size_t area_code_len);
// 取指定预报区当前有效的警报/注意报。请求失败返回 false（调用方保留“无预警”）。
bool jma_fetch_alerts(const char *office_code, const char *area_code, WeatherAlertData *alert);
