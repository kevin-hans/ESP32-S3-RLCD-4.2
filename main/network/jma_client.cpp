// 对接 JMA 的预报与警报 JSON（https://www.jma.go.jp/bosai/）。
#include "jma_client.h"

#include "network_http_client.h"

#include "app_metadata.h"
#include "jma_parser.h"
#include "qweather_response.h"

#include "esp_log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {
constexpr size_t kForecastResponseSize = 16 * 1024; // 实测最大约 8 KB
constexpr size_t kWarningResponseSize = 48 * 1024;  // 北海道约 34 KB，大头是市区町村级
constexpr size_t kUrlSize = 96;
constexpr const char *kForecastStage = "jma forecast";
constexpr const char *kWarningStage = "jma warning";

bool office_code_valid(const char *code)
{
    if (!code || strlen(code) != 6) {
        return false;
    }
    for (int i = 0; i < 6; ++i) {
        if (code[i] < '0' || code[i] > '9') {
            return false;
        }
    }
    return true;
}

bool build_url(char *out, size_t out_len, const char *kind, const char *office_code)
{
    if (!office_code_valid(office_code)) {
        return false;
    }
    const int n = snprintf(out, out_len, "https://www.jma.go.jp/bosai/%s/data/%s/%s.json", kind, kind, office_code);
    return n > 0 && static_cast<size_t>(n) < out_len;
}
} // namespace

int jma_fetch_forecast_overlay(const char *office_code,
                               WeatherData *weather,
                               WeatherForecastData *forecast,
                               char *area_code,
                               size_t area_code_len)
{
    if (!weather || !forecast) {
        return 0;
    }
    QweatherResponseBuffer response(kForecastStage, kForecastResponseSize, kUrlSize);
    if (!response || !build_url(response.request_url(), response.request_url_size(), "forecast", office_code)) {
        return 0;
    }
    if (http_get_text(response.request_url(), response.get(), response.size()) != ESP_OK) {
        ESP_LOGW(TAG, "jma forecast http failed");
        return 0;
    }
    QweatherJsonRoot root(response.get());
    if (!root) {
        return 0;
    }
    // 夜间图标：Open-Meteo 已按日出日落判定，100/101 对应的夜间版是 150/151。
    const int icon = atoi(weather->icon);
    const bool is_day = !(icon >= 150 && icon <= 153);
    return jma_apply_forecast_overlay(root.get(), weather, forecast, is_day, area_code, area_code_len);
}

bool jma_fetch_alerts(const char *office_code, const char *area_code, WeatherAlertData *alert)
{
    if (!alert) {
        return false;
    }
    QweatherResponseBuffer response(kWarningStage, kWarningResponseSize, kUrlSize);
    if (!response || !build_url(response.request_url(), response.request_url_size(), "warning", office_code)) {
        return false;
    }
    if (http_get_text(response.request_url(), response.get(), response.size()) != ESP_OK) {
        ESP_LOGW(TAG, "jma warning http failed");
        return false;
    }
    // 先裁掉市区町村级数据再解析，避免大文件占满堆。
    (void)jma_trim_warning_json(response.get());
    QweatherJsonRoot root(response.get());
    if (!root) {
        return false;
    }
    jma_parse_warnings(root.get(), area_code, alert);
    return true;
}
