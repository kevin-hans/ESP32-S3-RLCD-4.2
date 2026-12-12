// 校验 Open-Meteo 解析：使用真实响应样本（东京/杭州，不含任何个人信息），覆盖中文和日语文案。
#include "app_language.h"
#include "openmeteo_parser.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

namespace {
const char kForecastJson[] =
    "{\"latitude\":35.7,\"longitude\":139.6875,\"utc_offset_seconds\":32400,\"timezone\":\"Asia/Tokyo\","
    "\"current\":{\"time\":\"2026-12-12T13:15\",\"interval\":900,\"temperature_2m\":14.1,"
    "\"relative_humidity_2m\":72,\"weather_code\":1,\"is_day\":1},"
    "\"daily\":{\"time\":[\"2026-12-12\",\"2026-12-13\",\"2026-12-14\",\"2026-12-15\",\"2026-12-16\",\"2026-12-17\"],"
    "\"weather_code\":[3,55,63,3,3,80],"
    "\"temperature_2m_max\":[14.4,10.4,6.6,7.6,8.2,6.9],\"temperature_2m_min\":[7.5,5.7,5.4,3.0,1.9,4.8],"
    "\"sunrise\":[\"2026-12-12T06:41\",\"2026-12-13T06:41\",\"2026-12-14T06:42\",\"2026-12-15T06:43\",\"2026-12-16T06:43\",\"2026-12-17T06:44\"],"
    "\"sunset\":[\"2026-12-12T16:28\",\"2026-12-13T16:28\",\"2026-12-14T16:28\",\"2026-12-15T16:28\",\"2026-12-16T16:29\",\"2026-12-17T16:29\"],"
    "\"wind_speed_10m_max\":[2.14,1.60,2.71,2.32,2.58,2.37],\"wind_direction_10m_dominant\":[28,4,354,20,315,316]}}";
const char kAirJson[] =
    "{\"latitude\":35.700005,\"current\":{\"time\":\"2026-12-12T13:00\",\"interval\":3600,\"us_aqi\":138,\"pm2_5\":21.7}}";
const char kGeoZh[] =
    "{\"results\":[{\"id\":1808926,\"name\":\"杭州\",\"latitude\":30.29365,\"longitude\":120.16142,\"country_code\":\"CN\"}]}";
const char kGeoJa[] =
    "{\"results\":[{\"id\":1850147,\"name\":\"東京都\",\"latitude\":35.6895,\"longitude\":139.69171,\"country_code\":\"JP\"}]}";
const char kGeoEmpty[] = "{\"generationtime_ms\":0.19}";

struct Parsed {
    cJSON *root;
    explicit Parsed(const char *text) : root(cJSON_Parse(text)) { assert(root); }
    ~Parsed() { cJSON_Delete(root); }
};

void test_forecast_zh()
{
    language_set(Language::kZh);
    Parsed json(kForecastJson);
    WeatherData weather;
    WeatherForecastData forecast;
    assert(openmeteo_parse_forecast(json.root, &weather, &forecast));
    assert(strcmp(weather.temp, "14") == 0);
    assert(strcmp(weather.humidity, "72") == 0);
    assert(strcmp(weather.text, "少云") == 0);
    assert(strcmp(weather.icon, "100") == 0);
    assert(forecast.ready && forecast.count == 6);
    assert(strcmp(forecast.days[0].date, "2026-12-12") == 0);
    assert(strcmp(forecast.days[0].text, "阴") == 0);
    assert(strcmp(forecast.days[0].icon, "104") == 0);
    assert(strcmp(forecast.days[0].temp_max, "14") == 0 && strcmp(forecast.days[0].temp_min, "8") == 0);
    assert(strcmp(forecast.days[0].sunrise, "06:41") == 0 && strcmp(forecast.days[0].sunset, "16:28") == 0);
    assert(strcmp(forecast.days[0].wind_dir, "东北风") == 0); // 28° 落在 22.5°–67.5° 的东北扇区
    assert(strcmp(forecast.days[1].wind_dir, "北风") == 0);   // 4°
    assert(strcmp(forecast.days[0].wind_scale, "2") == 0);  // 2.14 m/s -> 2 级
    assert(strcmp(forecast.days[1].text, "毛毛雨") == 0);
    assert(strcmp(forecast.days[5].text, "阵雨") == 0);
    assert(forecast.advice[0] != '\0');
}

void test_forecast_ja()
{
    language_set(Language::kJa);
    Parsed json(kForecastJson);
    WeatherData weather;
    WeatherForecastData forecast;
    assert(openmeteo_parse_forecast(json.root, &weather, &forecast));
    assert(strcmp(weather.text, "ほぼ晴れ") == 0);
    assert(strcmp(forecast.days[0].text, "曇り") == 0);
    assert(strcmp(forecast.days[2].text, "雨") == 0);
    assert(strcmp(forecast.days[1].wind_dir, "北") == 0);
    assert(strcmp(forecast.days[4].wind_dir, "北西") == 0); // 315°
    language_set(Language::kZh);
}

void test_forecast_rejects_incomplete()
{
    WeatherData weather;
    WeatherForecastData forecast;
    Parsed no_current("{\"daily\":{\"time\":[\"2026-12-12\"],\"weather_code\":[1],\"temperature_2m_max\":[1],\"temperature_2m_min\":[0]}}");
    assert(!openmeteo_parse_forecast(no_current.root, &weather, &forecast));
    Parsed no_daily("{\"current\":{\"temperature_2m\":1,\"weather_code\":1}}");
    assert(!openmeteo_parse_forecast(no_daily.root, &weather, &forecast));
    Parsed bad_error("{\"error\":true,\"reason\":\"Cannot initialize\"}");
    assert(!openmeteo_parse_forecast(bad_error.root, &weather, &forecast));
    assert(!openmeteo_parse_forecast(nullptr, &weather, &forecast));
    assert(!forecast.ready);
}

void test_night_icon()
{
    assert(strcmp(openmeteo_icon_code(0, false), "150") == 0);
    assert(strcmp(openmeteo_icon_code(2, false), "151") == 0);
    assert(strcmp(openmeteo_icon_code(63, false), "306") == 0);
    assert(strcmp(openmeteo_icon_code(12345, true), "999") == 0);
}

void test_air()
{
    language_set(Language::kZh);
    Parsed json(kAirJson);
    WeatherAirData air;
    assert(openmeteo_parse_air(json.root, &air));
    assert(strcmp(air.aqi, "138") == 0 && strcmp(air.category, "轻度") == 0 && strcmp(air.pm2p5, "22") == 0);
    language_set(Language::kJa);
    assert(openmeteo_parse_air(json.root, &air));
    assert(strcmp(air.category, "注意") == 0);
    language_set(Language::kZh);
    Parsed bad("{\"current\":{}}");
    assert(!openmeteo_parse_air(bad.root, &air) && !air.ready);
    assert(openmeteo_air_category_id(50) == Str::AirCat0);
    assert(openmeteo_air_category_id(51) == Str::AirCat1);
    assert(openmeteo_air_category_id(301) == Str::AirCat5);
}

void test_geocoding()
{
    char name[32];
    char lat[16];
    char lon[16];
    Parsed zh(kGeoZh);
    assert(openmeteo_parse_geocoding(zh.root, name, sizeof(name), lat, sizeof(lat), lon, sizeof(lon)));
    assert(strcmp(name, "杭州") == 0);
    assert(strlen(lat) == 7 && strncmp(lat, "30.29", 5) == 0); // 4 位小数，末位随二进制舍入
    assert(strcmp(lon, "120.1614") == 0);
    Parsed ja(kGeoJa);
    assert(openmeteo_parse_geocoding(ja.root, name, sizeof(name), lat, sizeof(lat), lon, sizeof(lon)));
    assert(strcmp(name, "東京都") == 0 && strcmp(lat, "35.6895") == 0);
    Parsed empty(kGeoEmpty);
    assert(!openmeteo_parse_geocoding(empty.root, name, sizeof(name), lat, sizeof(lat), lon, sizeof(lon)));
    Parsed out_of_range("{\"results\":[{\"name\":\"x\",\"latitude\":123.0,\"longitude\":10.0}]}");
    assert(!openmeteo_parse_geocoding(out_of_range.root, name, sizeof(name), lat, sizeof(lat), lon, sizeof(lon)));
}

void test_helpers()
{
    assert(openmeteo_beaufort_from_ms(0.0) == 0);
    assert(openmeteo_beaufort_from_ms(1.6) == 2);
    assert(openmeteo_beaufort_from_ms(10.8) == 6);
    assert(openmeteo_beaufort_from_ms(40.0) == 12);
    assert(openmeteo_beaufort_from_ms(-1.0) == 0);
    assert(openmeteo_wind_dir_id(0) == Str::WindDirN);
    assert(openmeteo_wind_dir_id(359) == Str::WindDirN);
    assert(openmeteo_wind_dir_id(90) == Str::WindDirE);
    assert(openmeteo_wind_dir_id(225) == Str::WindDirSW);
    assert(openmeteo_coordinate_text_valid("35.6895") && openmeteo_coordinate_text_valid("-12.5"));
    assert(!openmeteo_coordinate_text_valid("") && !openmeteo_coordinate_text_valid("1&x=2"));
    assert(!openmeteo_coordinate_text_valid("--") && !openmeteo_coordinate_text_valid("1-2"));
    assert(!openmeteo_coordinate_text_valid(nullptr));
}
} // namespace

int main()
{
    test_forecast_zh();
    test_forecast_ja();
    test_forecast_rejects_incomplete();
    test_night_icon();
    test_air();
    test_geocoding();
    test_helpers();
    return 0;
}
