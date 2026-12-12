// 统一网络同步请求快照、用户反馈和事件位清理顺序。
#include "network_sync_requests.h"
#include "i18n.h"

#include "app_event_group.h"
#include "network_config_internal.h"
#include "network_diagnostics_catalog.h"
#include "network_diagnostics.h"
#include "ui_settings_feedback.h"
#include "ui_task_notify.h"
#include "wifi_portal_state.h"
#include "wifi_radio_services.h"
#include "wifi_radio_state.h"

namespace {

constexpr EventBits_t kNetworkRequestClearBits = kProvisioningSyncBit |
                                                 kManualNtpSyncBit |
                                                 kManualWeatherSyncBit |
                                                 kManualSayingSyncBit |
                                                 kVisibleWeatherSyncBit |
                                                 kVisibleSayingSyncBit |
                                                 kNetworkDiagBit |
                                                 kOtaCheckBit |
                                                 kOtaInstallBit;
constexpr const char *kNetworkRequestResetReason = "network request reset";
static_assert((kNetworkRequestClearBits & kManualWeatherSyncBit) != 0,
              "network request clear bits must include manual weather sync");
static_assert((kNetworkRequestClearBits & kOtaCheckBit) != 0 &&
                  (kNetworkRequestClearBits & kOtaInstallBit) != 0,
              "network request clear bits must include OTA request bits");
static_assert((kNetworkRequestClearBits & kNetworkStateChangedBit) == 0,
              "network runtime state notification is not a sync request");

void finish_requested_settings_sync(bool requested,
                                    SettingsSyncOp op,
                                    const char *status,
                                    EventBits_t bit,
                                    bool clear_bit)
{
    if (!requested) {
        return;
    }
    finish_settings_sync(op, status);
    if (clear_bit) {
        app_event_group_clear_bits(bit);
    }
}

void finish_requested_manual_syncs(const NetworkSyncRequestSnapshot &requests,
                                   const char *status,
                                   bool clear_bits)
{
    finish_requested_settings_sync(requests.manual_ntp,
                                   kSettingsSyncNtp,
                                   status,
                                   kManualNtpSyncBit,
                                   clear_bits);
    finish_requested_settings_sync(requests.manual_weather,
                                   kSettingsSyncWeather,
                                   status,
                                   kManualWeatherSyncBit,
                                   clear_bits);
    finish_requested_settings_sync(requests.manual_saying,
                                   kSettingsSyncSaying,
                                   status,
                                   kManualSayingSyncBit,
                                   clear_bits);
}

void clear_requested_visible_syncs(const NetworkSyncRequestSnapshot &requests)
{
    EventBits_t bits = 0;
    if (requests.visible_weather) {
        bits |= kVisibleWeatherSyncBit;
    }
    if (requests.visible_saying) {
        bits |= kVisibleSayingSyncBit;
    }
    if (bits != 0) {
        app_event_group_clear_bits(bits);
    }
}

} // namespace

NetworkSyncRequestSnapshot snapshot_network_sync_requests()
{
    // A loop must schedule and finish the same event snapshot even if another
    // task raises a new request while HTTPS is in progress.
    EventBits_t bits = app_event_group_get_bits();
    NetworkSyncRequestSnapshot requests;
    requests.provisioning = (bits & kProvisioningSyncBit) != 0;
    requests.manual_ntp = (bits & kManualNtpSyncBit) != 0;
    requests.manual_weather = (bits & kManualWeatherSyncBit) != 0;
    requests.manual_saying = (bits & kManualSayingSyncBit) != 0;
    requests.visible_weather = (bits & kVisibleWeatherSyncBit) != 0;
    requests.visible_saying = (bits & kVisibleSayingSyncBit) != 0;
    requests.diagnostics = (bits & kNetworkDiagBit) != 0;
    return requests;
}

EventBits_t network_sync_request_bits(const NetworkSyncRequestSnapshot &requests)
{
    EventBits_t bits = 0;
    if (requests.provisioning) {
        bits |= kProvisioningSyncBit;
    }
    if (requests.manual_ntp) {
        bits |= kManualNtpSyncBit;
    }
    if (requests.manual_weather) {
        bits |= kManualWeatherSyncBit;
    }
    if (requests.manual_saying) {
        bits |= kManualSayingSyncBit;
    }
    if (requests.visible_weather) {
        bits |= kVisibleWeatherSyncBit;
    }
    if (requests.visible_saying) {
        bits |= kVisibleSayingSyncBit;
    }
    if (requests.diagnostics) {
        bits |= kNetworkDiagBit;
    }
    return bits;
}

void clear_network_request_bits()
{
    clear_config_event_bits(kNetworkRequestClearBits,
                            kNetworkRequestResetReason);
}

void finish_settings_sync_and_clear_bit(SettingsSyncOp op,
                                        const char *status,
                                        EventBits_t bit)
{
    finish_requested_settings_sync(true, op, status, bit, true);
}

void set_network_diag_unavailable(const char *ip_location_text)
{
    network_diag_set_line(kNetworkDiagLocalIpLine, tr(Str::NetDiagLocalIpPh));
    network_diag_set_line(kNetworkDiagPublicIpLine, tr(Str::NetDiagPublicIpPh));
    network_diag_set_line(kNetworkDiagIpLocationLine, ip_location_text);
    network_diag_set_line(kNetworkDiagDnsLine, tr(Str::NetDiagDnsUnchecked));
    network_diag_set_line(kNetworkDiagWeatherLine, tr(Str::NetDiagWeatherUnchecked));
    network_diag_set_line(kNetworkDiagNtpLine, tr(Str::NetDiagNtpUnchecked));
    network_diag_set_line(kNetworkDiagSayingLine, tr(Str::NetDiagSayingUnchecked));
    network_diag_set_line(kNetworkDiagInternetLine, tr(Str::NetDiagInternetUnchecked));
    network_diag_set_line(kNetworkDiagOtaLine, tr(Str::NetDiagOtaUnchecked));
}

void finish_offline_network_requests(const NetworkSyncRequestSnapshot &requests)
{
    if (wifi_radio_on_load() && !setup_portal_active_load()) {
        stop_wifi_radio(true);
    }
    finish_requested_manual_syncs(requests, tr(Str::NetStatusOfflineMode), false);
    if (requests.diagnostics) {
        network_diag_begin();
        for (int i = 0; i < kNetworkDiagLineCount; ++i) {
            network_diag_set_line(i, tr(Str::NetStatusOfflineMode));
        }
        network_diag_finish();
        finish_settings_sync(kSettingsSyncNetworkDiag, tr(Str::NetStatusOfflineMode));
    }
    clear_network_request_bits();
}

void finish_unconfigured_network_requests(const NetworkSyncRequestSnapshot &requests)
{
    finish_requested_manual_syncs(requests, tr(Str::NetStatusWifiNotConfigured), true);
    clear_requested_visible_syncs(requests);
    if (requests.provisioning) {
        app_event_group_clear_bits(kProvisioningSyncBit);
    }
    if (requests.diagnostics) {
        network_diag_begin();
        set_network_diag_unavailable(tr(Str::NetDiagIpLocNoWifi));
        network_diag_finish();
        finish_network_diagnostics_sync();
    }
}

void finish_low_battery_network_requests(const NetworkSyncRequestSnapshot &requests)
{
    if (!requests.weather_due() && !requests.saying_due()) {
        return;
    }
    finish_requested_settings_sync(requests.manual_weather,
                                   kSettingsSyncWeather,
                                   tr(Str::NetSyncLowBattery),
                                   kManualWeatherSyncBit,
                                   true);
    finish_requested_settings_sync(requests.manual_saying,
                                   kSettingsSyncSaying,
                                   tr(Str::NetSyncLowBattery),
                                   kManualSayingSyncBit,
                                   true);
    clear_requested_visible_syncs(requests);
}

void finish_failed_sync_requests(const NetworkSyncRequestSnapshot &requests)
{
    if (requests.provisioning) {
        app_event_group_clear_bits(kProvisioningSyncBit);
    }
    if (requests.manual_ntp) {
        finish_settings_sync_and_clear_bit(kSettingsSyncNtp,
                                           tr(Str::NetSyncTimeFailed),
                                           kManualNtpSyncBit);
    }
    if (requests.manual_weather) {
        finish_settings_sync_and_clear_bit(kSettingsSyncWeather,
                                           tr(Str::NetSyncWeatherFailed),
                                           kManualWeatherSyncBit);
    }
    if (requests.manual_saying) {
        finish_settings_sync_and_clear_bit(kSettingsSyncSaying,
                                           tr(Str::NetSyncSayingFailed),
                                           kManualSayingSyncBit);
    }
    clear_requested_visible_syncs(requests);
}

void finish_successful_sync_requests(const NetworkSyncRequestSnapshot &requests,
                                     bool ntp_ok,
                                     bool weather_ok,
                                     bool saying_ok)
{
    if (requests.provisioning) {
        app_event_group_clear_bits(kProvisioningSyncBit);
    }
    if (requests.manual_ntp) {
        finish_settings_sync_and_clear_bit(kSettingsSyncNtp,
                                           ntp_ok ? tr(Str::NetSyncTimeDone) : tr(Str::NetSyncTimeFailed),
                                           kManualNtpSyncBit);
    }
    if (requests.manual_weather) {
        finish_settings_sync_and_clear_bit(kSettingsSyncWeather,
                                           weather_ok ? tr(Str::NetSyncWeatherDone) : tr(Str::NetSyncWeatherFailed),
                                           kManualWeatherSyncBit);
    }
    // Manual completion already wakes the settings UI through
    // finish_settings_sync(). Automatic boot success and visible-page
    // completion still need one explicit wake because weather publication
    // only sets the ready bit.
    if (!requests.manual_weather &&
        (weather_ok || requests.visible_weather)) {
        notify_ui_task();
    }
    if (requests.manual_saying) {
        finish_settings_sync_and_clear_bit(kSettingsSyncSaying,
                                           saying_ok ? tr(Str::NetSyncSayingDone) : tr(Str::NetSyncSayingFailed),
                                           kManualSayingSyncBit);
    }
    // A successful saying publication wakes the UI in daily_saying.cpp.
    // Preserve the failure wake so a visible page can leave its pending state.
    if (requests.visible_saying && !saying_ok) {
        notify_ui_task();
    }
    clear_requested_visible_syncs(requests);
}

void finish_network_diagnostics_sync()
{
    finish_settings_sync_and_clear_bit(kSettingsSyncNetworkDiag,
                                       tr(Str::NetSyncDiagDone),
                                       kNetworkDiagBit);
}
