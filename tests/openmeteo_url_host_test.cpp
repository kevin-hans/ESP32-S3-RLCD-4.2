// 校验 Open-Meteo URL：城市名编码、语言码白名单、经纬度注入防护和缓冲区边界。
#include "openmeteo_url.h"

#include <assert.h>
#include <string.h>

int main()
{
    char url[kOpenMeteoUrlSize];
    assert(build_openmeteo_geocoding_url(url, sizeof(url), "杭州", "zh") == kOpenMeteoUrlOk);
    assert(strcmp(url, "https://geocoding-api.open-meteo.com/v1/search?name=%E6%9D%AD%E5%B7%9E&count=1&language=zh&format=json") == 0);
    assert(build_openmeteo_geocoding_url(url, sizeof(url), "Tokyo", "ja") == kOpenMeteoUrlOk);
    assert(strstr(url, "name=Tokyo&count=1&language=ja") != nullptr);
    // 特殊字符必须被编码，不能拼出额外参数。
    assert(build_openmeteo_geocoding_url(url, sizeof(url), "a&language=en", "zh") == kOpenMeteoUrlOk);
    assert(strstr(url, "name=a%26language%3Den&count=1") != nullptr);
    assert(build_openmeteo_geocoding_url(url, sizeof(url), "", "zh") == kOpenMeteoUrlInvalidArgument);
    assert(build_openmeteo_geocoding_url(url, sizeof(url), "x", "en") == kOpenMeteoUrlInvalidArgument);
    assert(build_openmeteo_geocoding_url(url, sizeof(url), nullptr, "zh") == kOpenMeteoUrlInvalidArgument);
    assert(build_openmeteo_geocoding_url(url, 40, "Tokyo", "ja") == kOpenMeteoUrlTooLong);

    assert(build_openmeteo_forecast_url(url, sizeof(url), "35.6895", "139.6917") == kOpenMeteoUrlOk);
    assert(strstr(url, "latitude=35.6895&longitude=139.6917&current=") != nullptr);
    assert(strstr(url, "forecast_days=6") != nullptr && strstr(url, "wind_speed_unit=ms") != nullptr);
    assert(build_openmeteo_forecast_url(url, sizeof(url), "35.6&x=1", "139") == kOpenMeteoUrlInvalidArgument);
    assert(build_openmeteo_forecast_url(url, sizeof(url), "", "139") == kOpenMeteoUrlInvalidArgument);
    assert(build_openmeteo_forecast_url(url, 50, "35.6", "139.6") == kOpenMeteoUrlTooLong);

    assert(build_openmeteo_air_url(url, sizeof(url), "-33.87", "151.21") == kOpenMeteoUrlOk);
    assert(strstr(url, "air-quality-api.open-meteo.com") != nullptr && strstr(url, "us_aqi") != nullptr);
    assert(build_openmeteo_air_url(nullptr, 10, "1", "2") == kOpenMeteoUrlInvalidArgument);
    return 0;
}
