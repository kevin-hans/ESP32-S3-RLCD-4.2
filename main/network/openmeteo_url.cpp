// 构造 Open-Meteo 请求 URL：城市名做 URL 编码，经纬度只接受数字文本。
#include "openmeteo_url.h"

#include "network_url.h"
#include "openmeteo_parser.h"

#include <stdio.h>
#include <string.h>

namespace {
constexpr const char *kGeocodingFormat =
    "https://geocoding-api.open-meteo.com/v1/search?name=%s&count=1&language=%s&format=json";
// 实时 + 6 天预报；风速用 m/s，时区跟随坐标。
constexpr const char *kForecastFormat =
    "https://api.open-meteo.com/v1/forecast?latitude=%s&longitude=%s"
    "&current=temperature_2m,relative_humidity_2m,weather_code,is_day"
    "&daily=weather_code,temperature_2m_max,temperature_2m_min,sunrise,sunset,"
    "wind_speed_10m_max,wind_direction_10m_dominant"
    "&forecast_days=6&timezone=auto&wind_speed_unit=ms";
constexpr const char *kAirFormat =
    "https://air-quality-api.open-meteo.com/v1/air-quality?latitude=%s&longitude=%s"
    "&current=us_aqi,pm2_5&timezone=auto";

OpenMeteoUrlStatus finish(int written, size_t out_len)
{
    return written > 0 && static_cast<size_t>(written) < out_len ? kOpenMeteoUrlOk : kOpenMeteoUrlTooLong;
}

OpenMeteoUrlStatus build_coordinate_url(const char *format, char *out, size_t out_len, const char *lat, const char *lon)
{
    if (!out || out_len == 0 || !openmeteo_coordinate_text_valid(lat) || !openmeteo_coordinate_text_valid(lon)) {
        return kOpenMeteoUrlInvalidArgument;
    }
    return finish(snprintf(out, out_len, format, lat, lon), out_len);
}
} // namespace

OpenMeteoUrlStatus build_openmeteo_geocoding_url(char *out,
                                                 size_t out_len,
                                                 const char *name,
                                                 const char *language_code)
{
    if (!out || out_len == 0 || !name || name[0] == '\0' || !language_code ||
        (strcmp(language_code, "zh") != 0 && strcmp(language_code, "ja") != 0)) {
        return kOpenMeteoUrlInvalidArgument;
    }
    char encoded[192] = {};
    if (!url_encode_component(name, encoded, sizeof(encoded))) {
        return kOpenMeteoUrlTooLong;
    }
    return finish(snprintf(out, out_len, kGeocodingFormat, encoded, language_code), out_len);
}

OpenMeteoUrlStatus build_openmeteo_forecast_url(char *out, size_t out_len, const char *lat, const char *lon)
{
    return build_coordinate_url(kForecastFormat, out, out_len, lat, lon);
}

OpenMeteoUrlStatus build_openmeteo_air_url(char *out, size_t out_len, const char *lat, const char *lon)
{
    return build_coordinate_url(kAirFormat, out, out_len, lat, lon);
}
