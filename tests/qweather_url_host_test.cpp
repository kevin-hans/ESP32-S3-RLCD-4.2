// 验证 QWeather 各 endpoint URL、位置编码和容量错误分类。
#include "app_language.h"
#include "network_credentials_state.h"
#include "qweather_url.h"

#include <assert.h>
#include <string.h>

int main()
{
    static_assert(kQweatherRequestUrlSize == 384,
                  "QWeather request URL workspace contract changed");
    // API Host 由配网页写入；个人 Host 同时服务天气和地理接口。
    assert(network_credentials_state_init());
    network_credentials_store("ssid", "pass", "key", "abc.qweather.com", "", true, true, true, false);
    assert(strcmp(qweather_api_host(), "abc.qweather.com") == 0);
    assert(strcmp(qweather_geo_api_host(), "abc.qweather.com") == 0);

    char url[kQweatherRequestUrlSize] = {};
    assert(build_qweather_city_lookup_url(url, sizeof(url), "杭州") == kQweatherUrlOk);
    assert(strcmp(url,
                  "https://abc.qweather.com/geo/v2/city/lookup?location=%E6%9D%AD%E5%B7%9E&number=1&lang=zh") == 0);

    assert(build_qweather_alert_url(url, sizeof(url), "30.2875", "120.1536") == kQweatherUrlOk);
    assert(strcmp(url,
                  "https://abc.qweather.com/weatheralert/v1/current/30.2875/120.1536?lang=zh&localTime=true") == 0);

    assert(build_qweather_now_url(url, sizeof(url), "101210101") == kQweatherUrlOk);
    assert(strcmp(url,
                  "https://abc.qweather.com/v7/weather/now?location=101210101&lang=zh&unit=m") == 0);

    assert(build_qweather_daily_url(url, sizeof(url), "101210101", 7) == kQweatherUrlOk);
    assert(strcmp(url,
                  "https://abc.qweather.com/v7/weather/7d?location=101210101&lang=zh&unit=m") == 0);

    assert(build_qweather_air_url(url, sizeof(url), "101210101") == kQweatherUrlOk);
    assert(strcmp(url,
                  "https://abc.qweather.com/v7/air/now?location=101210101&lang=zh") == 0);

    assert(build_qweather_air_url(url, sizeof(url), "1") == kQweatherUrlOk);
    size_t required_url_size = strlen(url) + 1;
    char exact[128] = {};
    assert(build_qweather_air_url(exact, required_url_size, "1") == kQweatherUrlOk);
    char short_url[128] = "old";
    assert(build_qweather_air_url(short_url, required_url_size - 1, "1") ==
           kQweatherUrlTooLong);
    assert(short_url[0] == '\0');

    char long_location[64] = {};
    memset(long_location, '/', sizeof(long_location) - 1);
    strlcpy(url, "unchanged", sizeof(url));
    assert(build_qweather_city_lookup_url(url,
                                          sizeof(url),
                                          long_location) == kQweatherUrlLocationTooLong);
    assert(strcmp(url, "unchanged") == 0);

    assert(build_qweather_now_url(url, sizeof(url), nullptr) == kQweatherUrlInvalidArgument);
    assert(build_qweather_alert_url(url, sizeof(url), nullptr, "120") ==
           kQweatherUrlInvalidArgument);
    assert(build_qweather_air_url(nullptr, sizeof(url), "101210101") ==
           kQweatherUrlInvalidArgument);
    assert(build_qweather_air_url(url, 0, "101210101") == kQweatherUrlInvalidArgument);

    char max_encoded_location[43] = {};
    memset(max_encoded_location, '/', sizeof(max_encoded_location) - 1);
    assert(build_qweather_city_lookup_url(url,
                                          sizeof(url),
                                          max_encoded_location) == kQweatherUrlOk);
    assert(build_qweather_now_url(url,
                                  sizeof(url),
                                  max_encoded_location) == kQweatherUrlOk);
    assert(build_qweather_daily_url(url,
                                    sizeof(url),
                                    max_encoded_location,
                                    7) == kQweatherUrlOk);
    assert(build_qweather_air_url(url,
                                  sizeof(url),
                                  max_encoded_location) == kQweatherUrlOk);

    // 切到日语后，所有请求的 lang 参数跟随语言；切回中文后恢复。
    language_set(Language::kJa);
    assert(build_qweather_city_lookup_url(url, sizeof(url), "東京") == kQweatherUrlOk);
    assert(strstr(url, "&number=1&lang=ja") != nullptr && strstr(url, "lang=zh") == nullptr);
    assert(build_qweather_alert_url(url, sizeof(url), "35.68", "139.69") == kQweatherUrlOk);
    assert(strcmp(url, "https://abc.qweather.com/weatheralert/v1/current/35.68/139.69?lang=ja&localTime=true") == 0);
    assert(build_qweather_now_url(url, sizeof(url), "101210101") == kQweatherUrlOk);
    assert(strcmp(url, "https://abc.qweather.com/v7/weather/now?location=101210101&lang=ja&unit=m") == 0);
    assert(build_qweather_daily_url(url, sizeof(url), "101210101", 3) == kQweatherUrlOk);
    assert(strcmp(url, "https://abc.qweather.com/v7/weather/3d?location=101210101&lang=ja&unit=m") == 0);
    assert(build_qweather_air_url(url, sizeof(url), "101210101") == kQweatherUrlOk);
    assert(strcmp(url, "https://abc.qweather.com/v7/air/now?location=101210101&lang=ja") == 0);
    language_set(Language::kZh);
    assert(build_qweather_now_url(url, sizeof(url), "101210101") == kQweatherUrlOk);
    assert(strstr(url, "lang=zh") != nullptr);
    return 0;
}
