// 声明 Wi-Fi 凭据与天气 API Key 的跨任务窄复制接口。
#pragma once

#include <stddef.h>

inline constexpr size_t kNetworkWifiSsidLen = 33;
inline constexpr size_t kNetworkWifiPasswordLen = 65;
inline constexpr size_t kNetworkWeatherApiKeyLen = 96;
inline constexpr size_t kNetworkWeatherApiHostLen = 64;
inline constexpr size_t kNetworkTimezoneLen = 48;
inline constexpr const char *kNetworkTimezoneDefault = "CST-8";

struct NetworkCredentialsAvailability {
    bool wifi_configured = false;
    bool weather_api_key_configured = false;
    bool weather_api_host_configured = false;
    bool timezone_configured = false;
};

bool network_credentials_state_init();
// ESP-IDF STA-sized outputs use all bytes for maximum-length fields and are
// therefore not NUL-terminated in that one valid boundary case.
bool network_wifi_credentials_copy(char *ssid,
                                   size_t ssid_len,
                                   char *password,
                                   size_t password_len);
NetworkCredentialsAvailability network_credentials_availability();
void network_credentials_store(const char *ssid,
                               const char *password,
                               const char *weather_api_key,
                               const char *weather_api_host,
                               const char *timezone,
                               bool wifi_configured,
                               bool weather_api_key_configured,
                               bool weather_api_host_configured,
                               bool timezone_configured);
void network_credentials_clear();
bool network_wifi_credentials_configured();
bool network_weather_api_key_configured();
bool network_weather_api_host_configured();
bool network_timezone_configured();
bool network_all_online_credentials_configured();
bool network_wifi_ssid_snapshot(char *out, size_t out_len);
bool network_weather_api_key_snapshot(char *out, size_t out_len);
bool network_weather_api_host_snapshot(char *out, size_t out_len);
// Returns the current TZ (user-configured or kNetworkTimezoneDefault). Never empty.
void network_timezone_snapshot(char *out, size_t out_len);
// Applies the current TZ to the C library (setenv + tzset). Safe to call anytime.
void network_apply_timezone();
