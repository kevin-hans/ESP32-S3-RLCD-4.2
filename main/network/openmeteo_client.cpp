// 对接 Open-Meteo 的地理编码、预报和空气质量接口。
#include "openmeteo_client.h"

#include "network_http_client.h"

#include "app_language.h"
#include "app_metadata.h"
#include "app_text_format.h"
#include "openmeteo_parser.h"
#include "openmeteo_url.h"
#include "qweather_response.h"

#include "esp_log.h"

#include <string.h>

namespace {
constexpr size_t kGeocodingResponseSize = 2048;
constexpr size_t kForecastResponseSize = 4096;
constexpr size_t kAirResponseSize = 1536;
constexpr const char *kGeocodingStage = "open-meteo geocoding";
constexpr const char *kForecastStage = "open-meteo forecast";
constexpr const char *kAirStage = "open-meteo air";
constexpr const char *kJapaneseCitySuffixes[] = {"市", "都", "府", "県"};
constexpr size_t kCandidateNameSize = 48;

// 一次地理编码请求。NotFound 表示服务正常但没有匹配结果。
OpenMeteoLookupStatus geocode_once(const char *name,
                                   char *city_name,
                                   size_t city_name_len,
                                   char *lat_out,
                                   size_t lat_len,
                                   char *lon_out,
                                   size_t lon_len)
{
    QweatherResponseBuffer response(kGeocodingStage, kGeocodingResponseSize, kOpenMeteoUrlSize);
    if (!response) {
        return kOpenMeteoLookupError;
    }
    if (build_openmeteo_geocoding_url(response.request_url(),
                                      response.request_url_size(),
                                      name,
                                      language_api_code(language_get())) != kOpenMeteoUrlOk) {
        return kOpenMeteoLookupError;
    }
    if (http_get_text(response.request_url(), response.get(), response.size()) != ESP_OK) {
        ESP_LOGW(TAG, "open-meteo geocoding http failed");
        return kOpenMeteoLookupError;
    }
    QweatherJsonRoot root(response.get());
    if (!root) {
        log_response_preview(kGeocodingStage, response.get());
        return kOpenMeteoLookupError;
    }
    if (!openmeteo_parse_geocoding(root.get(), city_name, city_name_len, lat_out, lat_len, lon_out, lon_len)) {
        return kOpenMeteoLookupNotFound;
    }
    return kOpenMeteoLookupOk;
}

bool ends_with_japanese_admin_suffix(const char *name)
{
    const size_t len = strlen(name);
    for (const char *suffix : kJapaneseCitySuffixes) {
        const size_t suffix_len = strlen(suffix);
        if (len >= suffix_len && strcmp(name + len - suffix_len, suffix) == 0) {
            return true;
        }
    }
    return false;
}
} // namespace

OpenMeteoLookupStatus openmeteo_lookup_city_status(const char *name,
                                                   char *city_name,
                                                   size_t city_name_len,
                                                   char *lat_out,
                                                   size_t lat_len,
                                                   char *lon_out,
                                                   size_t lon_len)
{
    if (!name || name[0] == '\0' || !app_text::output_buffer_available(city_name, city_name_len) ||
        !app_text::output_buffer_available(lat_out, lat_len) || !app_text::output_buffer_available(lon_out, lon_len)) {
        return kOpenMeteoLookupError;
    }
    OpenMeteoLookupStatus status = geocode_once(name, city_name, city_name_len, lat_out, lat_len, lon_out, lon_len);
    if (status != kOpenMeteoLookupNotFound || ends_with_japanese_admin_suffix(name)) {
        return status;
    }
    // 常见写法省略行政区划后缀（东京、大阪、京都…），补上后缀再试。
    for (const char *suffix : kJapaneseCitySuffixes) {
        char candidate[kCandidateNameSize];
        if (strlcpy(candidate, name, sizeof(candidate)) >= sizeof(candidate) ||
            strlcat(candidate, suffix, sizeof(candidate)) >= sizeof(candidate)) {
            break;
        }
        status = geocode_once(candidate, city_name, city_name_len, lat_out, lat_len, lon_out, lon_len);
        if (status != kOpenMeteoLookupNotFound) {
            return status;
        }
    }
    return kOpenMeteoLookupNotFound;
}

bool openmeteo_fetch_forecast(const char *lat, const char *lon, WeatherData *weather, WeatherForecastData *forecast)
{
    if (!weather || !forecast) {
        return false;
    }
    QweatherResponseBuffer response(kForecastStage, kForecastResponseSize, kOpenMeteoUrlSize);
    if (!response ||
        build_openmeteo_forecast_url(response.request_url(), response.request_url_size(), lat, lon) !=
            kOpenMeteoUrlOk) {
        return false;
    }
    if (http_get_text(response.request_url(), response.get(), response.size()) != ESP_OK) {
        ESP_LOGW(TAG, "open-meteo forecast http failed");
        return false;
    }
    QweatherJsonRoot root(response.get());
    if (!root) {
        log_response_preview(kForecastStage, response.get());
        return false;
    }
    if (!openmeteo_parse_forecast(root.get(), weather, forecast)) {
        ESP_LOGW(TAG, "open-meteo forecast parse failed");
        return false;
    }
    return true;
}

bool openmeteo_fetch_air(const char *lat, const char *lon, WeatherAirData *air)
{
    if (!air) {
        return false;
    }
    QweatherResponseBuffer response(kAirStage, kAirResponseSize, kOpenMeteoUrlSize);
    if (!response ||
        build_openmeteo_air_url(response.request_url(), response.request_url_size(), lat, lon) != kOpenMeteoUrlOk) {
        return false;
    }
    if (http_get_text(response.request_url(), response.get(), response.size()) != ESP_OK) {
        return false;
    }
    QweatherJsonRoot root(response.get());
    return root && openmeteo_parse_air(root.get(), air);
}
