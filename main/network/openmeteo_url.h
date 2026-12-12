// 声明 Open-Meteo 地理编码、预报和空气质量请求 URL 的构造接口。
#pragma once

#include <stddef.h>

inline constexpr size_t kOpenMeteoUrlSize = 512;

enum OpenMeteoUrlStatus {
    kOpenMeteoUrlOk = 0,
    kOpenMeteoUrlInvalidArgument = 1,
    kOpenMeteoUrlTooLong = 2,
};

// language_code 为 "zh" / "ja"，决定地理编码返回的地名语言。
OpenMeteoUrlStatus build_openmeteo_geocoding_url(char *out,
                                                 size_t out_len,
                                                 const char *name,
                                                 const char *language_code);
OpenMeteoUrlStatus build_openmeteo_forecast_url(char *out, size_t out_len, const char *lat, const char *lon);
OpenMeteoUrlStatus build_openmeteo_air_url(char *out, size_t out_len, const char *lat, const char *lon);
