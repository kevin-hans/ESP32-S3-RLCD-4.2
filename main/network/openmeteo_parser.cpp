// 将 Open-Meteo 的 JSON 响应转换为项目通用的天气数据结构。
#include "openmeteo_parser.h"

#include "qweather_forecast_parser.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace {
constexpr const char *kFallbackIconCode = "999";
constexpr int kSunTimePrefixLen = 11; // "2026-12-12T" 之后才是 HH:MM
constexpr size_t kSunTimeTextLen = 5;

const cJSON *object_item(const cJSON *obj, const char *name)
{
    return cJSON_IsObject(obj) ? cJSON_GetObjectItemCaseSensitive(obj, name) : nullptr;
}

bool number_value(const cJSON *item, double *out)
{
    if (!cJSON_IsNumber(item) || !out || !isfinite(item->valuedouble)) {
        return false;
    }
    *out = item->valuedouble;
    return true;
}

bool array_number(const cJSON *array, int index, double *out)
{
    return number_value(cJSON_IsArray(array) ? cJSON_GetArrayItem(array, index) : nullptr, out);
}

void format_rounded(double value, char *out, size_t out_len)
{
    snprintf(out, out_len, "%ld", lround(value));
}

void copy_sun_time(const cJSON *array, int index, char *out, size_t out_len)
{
    out[0] = '\0';
    const cJSON *item = cJSON_IsArray(array) ? cJSON_GetArrayItem(array, index) : nullptr;
    if (!cJSON_IsString(item) || !item->valuestring ||
        strlen(item->valuestring) < static_cast<size_t>(kSunTimePrefixLen) + kSunTimeTextLen ||
        out_len <= kSunTimeTextLen) {
        return;
    }
    memcpy(out, item->valuestring + kSunTimePrefixLen, kSunTimeTextLen);
    out[kSunTimeTextLen] = '\0';
}

bool format_coordinate(double value, double limit, char *out, size_t out_len)
{
    if (!out || out_len == 0 || fabs(value) > limit) {
        return false;
    }
    const int written = snprintf(out, out_len, "%.4f", value);
    return written > 0 && static_cast<size_t>(written) < out_len;
}
} // namespace

const char *openmeteo_icon_code(int wmo_code, bool is_day)
{
    switch (wmo_code) {
    case 0:
    case 1:
        return is_day ? "100" : "150";
    case 2:
        return is_day ? "101" : "151";
    case 3:
        return "104";
    case 45:
    case 48:
        return "501";
    case 51:
    case 53:
    case 55:
        return "309";
    case 56:
    case 57:
    case 66:
    case 67:
        return "313";
    case 61:
        return "305";
    case 63:
        return "306";
    case 65:
        return "307";
    case 71:
        return "400";
    case 73:
        return "401";
    case 75:
        return "402";
    case 77:
        return "499";
    case 80:
        return "300";
    case 81:
        return "301";
    case 82:
        return "310";
    case 85:
    case 86:
        return "407";
    case 95:
        return "302";
    case 96:
    case 99:
        return "304";
    default:
        return kFallbackIconCode;
    }
}

Str openmeteo_weather_text_id(int wmo_code)
{
    switch (wmo_code) {
    case 0:
        return Str::WmoClear;
    case 1:
        return Str::WmoMainlyClear;
    case 2:
        return Str::WmoPartlyCloudy;
    case 3:
        return Str::WmoOvercast;
    case 45:
    case 48:
        return Str::WmoFog;
    case 51:
    case 53:
    case 55:
        return Str::WmoDrizzle;
    case 56:
    case 57:
    case 66:
    case 67:
        return Str::WmoFreezingRain;
    case 61:
        return Str::WmoLightRain;
    case 63:
        return Str::WmoRain;
    case 65:
        return Str::WmoHeavyRain;
    case 71:
        return Str::WmoLightSnow;
    case 73:
        return Str::WmoSnow;
    case 75:
        return Str::WmoHeavySnow;
    case 77:
        return Str::WmoSnowGrains;
    case 80:
        return Str::WmoShowers;
    case 81:
        return Str::WmoHeavyShowers;
    case 82:
        return Str::WmoViolentShowers;
    case 85:
        return Str::WmoSnowShowers;
    case 86:
        return Str::WmoHeavySnowShowers;
    case 95:
        return Str::WmoThunderstorm;
    case 96:
    case 99:
        return Str::WmoThunderHail;
    default:
        return Str::WmoOvercast;
    }
}

int openmeteo_beaufort_from_ms(double speed_ms)
{
    static constexpr double kLimits[] = {0.3, 1.6, 3.4, 5.5, 8.0, 10.8, 13.9, 17.2, 20.8, 24.5, 28.5, 32.7};
    if (!(speed_ms >= 0.0)) {
        return 0;
    }
    int scale = 0;
    for (double limit : kLimits) {
        if (speed_ms < limit) {
            return scale;
        }
        ++scale;
    }
    return scale; // 12
}

Str openmeteo_wind_dir_id(double degrees)
{
    static constexpr Str kNames[] = {Str::WindDirN,  Str::WindDirNE, Str::WindDirE,  Str::WindDirSE,
                                     Str::WindDirS,  Str::WindDirSW, Str::WindDirW,  Str::WindDirNW};
    double normalized = fmod(degrees, 360.0);
    if (normalized < 0.0) {
        normalized += 360.0;
    }
    const int sector = static_cast<int>((normalized + 22.5) / 45.0) % 8;
    return kNames[sector];
}

Str openmeteo_air_category_id(int us_aqi)
{
    if (us_aqi <= 50) {
        return Str::AirCat0;
    }
    if (us_aqi <= 100) {
        return Str::AirCat1;
    }
    if (us_aqi <= 150) {
        return Str::AirCat2;
    }
    if (us_aqi <= 200) {
        return Str::AirCat3;
    }
    if (us_aqi <= 300) {
        return Str::AirCat4;
    }
    return Str::AirCat5;
}

bool openmeteo_coordinate_text_valid(const char *text)
{
    if (!text || text[0] == '\0' || strlen(text) > 15) {
        return false;
    }
    bool digit_seen = false;
    for (const char *p = text; *p; ++p) {
        if (*p >= '0' && *p <= '9') {
            digit_seen = true;
        } else if (*p == '-' && p == text) {
            continue;
        } else if (*p != '.') {
            return false;
        }
    }
    return digit_seen;
}

bool openmeteo_parse_geocoding(const cJSON *root,
                               char *name,
                               size_t name_len,
                               char *lat,
                               size_t lat_len,
                               char *lon,
                               size_t lon_len)
{
    const cJSON *results = object_item(root, "results");
    const cJSON *first = cJSON_IsArray(results) ? cJSON_GetArrayItem(results, 0) : nullptr;
    if (!cJSON_IsObject(first)) {
        return false;
    }
    double latitude = 0.0;
    double longitude = 0.0;
    if (!number_value(object_item(first, "latitude"), &latitude) ||
        !number_value(object_item(first, "longitude"), &longitude)) {
        return false;
    }
    char lat_text[16] = {};
    char lon_text[16] = {};
    if (!format_coordinate(latitude, 90.0, lat_text, sizeof(lat_text)) ||
        !format_coordinate(longitude, 180.0, lon_text, sizeof(lon_text))) {
        return false;
    }
    if (name && name_len > 0) {
        const cJSON *name_item = object_item(first, "name");
        strlcpy(name, cJSON_IsString(name_item) && name_item->valuestring ? name_item->valuestring : "", name_len);
    }
    if (lat && lat_len > strlen(lat_text)) {
        strlcpy(lat, lat_text, lat_len);
    }
    if (lon && lon_len > strlen(lon_text)) {
        strlcpy(lon, lon_text, lon_len);
    }
    return true;
}

bool openmeteo_parse_forecast(const cJSON *root, WeatherData *weather, WeatherForecastData *forecast)
{
    if (!weather || !forecast) {
        return false;
    }
    *forecast = WeatherForecastData{};

    const cJSON *current = object_item(root, "current");
    double temperature = 0.0;
    double code = 0.0;
    if (!number_value(object_item(current, "temperature_2m"), &temperature) ||
        !number_value(object_item(current, "weather_code"), &code)) {
        return false;
    }
    double humidity = 0.0;
    double is_day = 1.0;
    (void)number_value(object_item(current, "is_day"), &is_day);

    const cJSON *daily = object_item(root, "daily");
    const cJSON *codes = object_item(daily, "weather_code");
    const cJSON *dates = object_item(daily, "time");
    const cJSON *max_temps = object_item(daily, "temperature_2m_max");
    const cJSON *min_temps = object_item(daily, "temperature_2m_min");
    const cJSON *sunrise = object_item(daily, "sunrise");
    const cJSON *sunset = object_item(daily, "sunset");
    const cJSON *wind_speed = object_item(daily, "wind_speed_10m_max");
    const cJSON *wind_dir = object_item(daily, "wind_direction_10m_dominant");
    if (!cJSON_IsArray(dates) || !cJSON_IsArray(codes) || !cJSON_IsArray(max_temps) ||
        !cJSON_IsArray(min_temps)) {
        return false;
    }

    int count = cJSON_GetArraySize(dates);
    if (count > kWeatherForecastDays) {
        count = kWeatherForecastDays;
    }
    for (int i = 0; i < count; ++i) {
        const cJSON *date = cJSON_GetArrayItem(dates, i);
        double day_code = 0.0;
        double t_max = 0.0;
        double t_min = 0.0;
        if (!cJSON_IsString(date) || !date->valuestring || strlen(date->valuestring) != 10 ||
            !array_number(codes, i, &day_code) || !array_number(max_temps, i, &t_max) ||
            !array_number(min_temps, i, &t_min)) {
            continue;
        }
        WeatherForecastDay &day = forecast->days[forecast->count];
        day = WeatherForecastDay{};
        strlcpy(day.date, date->valuestring, sizeof(day.date));
        strlcpy(day.text, tr(openmeteo_weather_text_id(static_cast<int>(day_code))), sizeof(day.text));
        strlcpy(day.icon, openmeteo_icon_code(static_cast<int>(day_code), true), sizeof(day.icon));
        format_rounded(t_max, day.temp_max, sizeof(day.temp_max));
        format_rounded(t_min, day.temp_min, sizeof(day.temp_min));
        double speed = 0.0;
        if (array_number(wind_speed, i, &speed)) {
            snprintf(day.wind_scale, sizeof(day.wind_scale), "%d", openmeteo_beaufort_from_ms(speed));
        }
        double degrees = 0.0;
        if (array_number(wind_dir, i, &degrees)) {
            strlcpy(day.wind_dir, tr(openmeteo_wind_dir_id(degrees)), sizeof(day.wind_dir));
        }
        copy_sun_time(sunrise, i, day.sunrise, sizeof(day.sunrise));
        copy_sun_time(sunset, i, day.sunset, sizeof(day.sunset));
        day.valid = true;
        ++forecast->count;
    }
    forecast->ready = forecast->count > 0;
    if (!forecast->ready) {
        return false;
    }
    time(&forecast->updated_at);
    strlcpy(forecast->advice, weather_advice_for_day(forecast->days[0]), sizeof(forecast->advice));

    format_rounded(temperature, weather->temp, sizeof(weather->temp));
    if (number_value(object_item(current, "relative_humidity_2m"), &humidity)) {
        format_rounded(humidity, weather->humidity, sizeof(weather->humidity));
    } else {
        weather->humidity[0] = '\0';
    }
    const int wmo = static_cast<int>(code);
    strlcpy(weather->text, tr(openmeteo_weather_text_id(wmo)), sizeof(weather->text));
    strlcpy(weather->icon, openmeteo_icon_code(wmo, is_day != 0.0), sizeof(weather->icon));
    return true;
}

bool openmeteo_parse_air(const cJSON *root, WeatherAirData *air)
{
    if (!air) {
        return false;
    }
    *air = WeatherAirData{};
    const cJSON *current = object_item(root, "current");
    double aqi = 0.0;
    if (!number_value(object_item(current, "us_aqi"), &aqi) || aqi < 0.0 || aqi > 1000.0) {
        return false;
    }
    const int aqi_value = static_cast<int>(lround(aqi));
    snprintf(air->aqi, sizeof(air->aqi), "%d", aqi_value);
    strlcpy(air->category, tr(openmeteo_air_category_id(aqi_value)), sizeof(air->category));
    double pm25 = 0.0;
    if (number_value(object_item(current, "pm2_5"), &pm25) && pm25 >= 0.0) {
        format_rounded(pm25, air->pm2p5, sizeof(air->pm2p5));
    }
    air->ready = true;
    time(&air->updated_at);
    return true;
}
