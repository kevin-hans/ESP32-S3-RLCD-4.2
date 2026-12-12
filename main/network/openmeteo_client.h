// 声明 Open-Meteo（无需 API 密钥）城市查询、天气预报和空气质量请求接口。
#pragma once

#include "weather_types.h"

#include <stddef.h>

enum OpenMeteoLookupStatus {
    kOpenMeteoLookupOk = 0,
    kOpenMeteoLookupNotFound = 1,
    kOpenMeteoLookupError = 2,
};

// 按名称查城市。地理编码要求名称完全匹配（“东京”查不到，“东京都”可以），
// 所以未命中时依次补“市/都/府/県”重试。
OpenMeteoLookupStatus openmeteo_lookup_city_status(const char *name,
                                                   char *city_name,
                                                   size_t city_name_len,
                                                   char *lat_out,
                                                   size_t lat_len,
                                                   char *lon_out,
                                                   size_t lon_len);
// 一次请求取回实时天气和 6 天预报。
bool openmeteo_fetch_forecast(const char *lat,
                              const char *lon,
                              WeatherData *weather,
                              WeatherForecastData *forecast);
bool openmeteo_fetch_air(const char *lat, const char *lon, WeatherAirData *air);
