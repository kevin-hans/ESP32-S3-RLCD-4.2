// 生成网络、声音、显示和系统设置的二级菜单动态文案。
#include "ui_settings_content.h"

#include "app_constexpr.h"
#include "app_metadata.h"
#include "custom_assets.h"
#include "app_language.h"
#include "dashboard_state.h"
#include "news_source.h"
#include "i18n.h"
#include "manual_weather_city_state.h"
#include "offline_mode_state.h"
#include "ui_settings_confirmation_state.h"
#include "ui_gallery_rotation_state.h"
#include "ui_text_format.h"
#include "weather_city_contract.h"

#include <esp_log.h>
#include <stdarg.h>
#include <stdio.h>

namespace {
#define SETTINGS_SECONDARY_FORMAT_FAILED_FORMAT "settings secondary text format failed index=%d"
#define SETTINGS_SECONDARY_INDEX_OUT_OF_RANGE_FORMAT "settings secondary text index out of range: %d"

constexpr const char *kSettingsContentLogTexts[] = {
    SETTINGS_SECONDARY_FORMAT_FAILED_FORMAT,
    SETTINGS_SECONDARY_INDEX_OUT_OF_RANGE_FORMAT,
};

static_assert(kSettingsSecondaryTextSize > 1,
              "settings secondary text buffer must fit text and NUL");
static_assert(array_count(kSettingsContentLogTexts) > 0,
              "settings content log registry must not be empty");
static_assert(cstr_array_nonempty(kSettingsContentLogTexts),
              "settings content logs must be non-empty");
} // namespace

void set_secondary_text(char items[][kSettingsSecondaryTextSize],
                        int index,
                        const char *text)
{
    if (!settings_secondary_index_valid(index)) {
        ESP_LOGW(TAG, SETTINGS_SECONDARY_INDEX_OUT_OF_RANGE_FORMAT, index);
        return;
    }
    ui_text::copy(items[index], kSettingsSecondaryTextSize, text);
}

void format_secondary_text(char items[][kSettingsSecondaryTextSize],
                           int index,
                           const char *format,
                           ...)
{
    if (!settings_secondary_index_valid(index)) {
        ESP_LOGW(TAG, SETTINGS_SECONDARY_INDEX_OUT_OF_RANGE_FORMAT, index);
        return;
    }
    items[index][0] = '\0';
    va_list args;
    va_start(args, format);
    int written = vsnprintf(items[index],
                            kSettingsSecondaryTextSize,
                            format ? format : "",
                            args);
    va_end(args);
    if (ui_text::format_failed(written, kSettingsSecondaryTextSize)) {
        items[index][0] = '\0';
        ESP_LOGW(TAG, SETTINGS_SECONDARY_FORMAT_FAILED_FORMAT, index);
    }
}

bool settings_secondary_index_valid(int index)
{
    return index >= 0 && index < kSettingsSecondaryMaxCount;
}

void populate_settings_secondary_items(
    int primary,
    const SettingsSecondaryStateSnapshot &state,
    char secondary_items[][kSettingsSecondaryTextSize])
{
    if (primary == kSettingsPrimaryNetwork) {
        set_secondary_text(secondary_items, kNetworkSettingsNtpItem, tr(Str::SettingsSyncTime));
        set_secondary_text(secondary_items, kNetworkSettingsWeatherItem, tr(Str::SettingsSyncWeather));
        set_secondary_text(secondary_items, kNetworkSettingsSayingItem, tr(Str::SettingsSyncSaying));
        char weather_city[kManualWeatherCityLen] = {};
        if (manual_weather_city_snapshot(weather_city, sizeof(weather_city))) {
            format_secondary_text(secondary_items,
                                  kNetworkSettingsWeatherCityItem,
                                  tr(Str::SettingsWeatherCityFmt),
                                  weather_city);
        } else {
            set_secondary_text(secondary_items,
                               kNetworkSettingsWeatherCityItem,
                               tr(Str::SettingsWeatherCityAuto));
        }
    } else if (primary == kSettingsPrimarySound) {
        format_secondary_text(secondary_items,
                              kSoundSettingsVolumeItem,
                              tr(Str::SettingsVolumeFmt),
                              static_cast<int>(state.volume_percent));
        format_secondary_text(secondary_items,
                              kSoundSettingsSoundItem,
                              tr(Str::SettingsSoundChoiceFmt),
                              static_cast<int>(state.sound_index) + 1);
        set_secondary_text(secondary_items, kSoundSettingsHourlyItem, tr(Str::SettingsHourly));
        set_secondary_text(secondary_items, kSoundSettingsAllDayItem, tr(Str::SettingsAllDay));
    } else if (primary == kSettingsPrimaryDisplay) {
        set_secondary_text(secondary_items,
                           kDisplaySettingsPageSwitchItem,
                           tr(Str::SettingsPageSwitch));
        set_secondary_text(secondary_items,
                           kDisplaySettingsOrderItem,
                           tr(Str::SettingsPageOrder));
        if (state.alarm_enabled) {
            format_secondary_text(secondary_items,
                                  kDisplaySettingsAlarmItem,
                                  tr(Str::SettingsAlarmFmt),
                                  static_cast<int>(state.alarm_enabled_count));
        } else {
            set_secondary_text(secondary_items,
                               kDisplaySettingsAlarmItem,
                               tr(Str::SettingsAlarmOff));
        }
        set_secondary_text(secondary_items,
                           kDisplaySettingsXiaozhiAutoReturnItem,
                           tr(Str::SettingsXiaozhiSaver));
        format_secondary_text(
            secondary_items,
            kDisplaySettingsGalleryRotationItem,
            tr(Str::SettingsGalleryFmt),
            effective_gallery_rotation_label(gallery_rotation_period_load(),
                                             custom_assets_gallery_count()));
        set_secondary_text(secondary_items,
                           kDisplaySettingsLanguageItem,
                           tr(Str::SettingsLanguage));
        {
            static const Str kPetKindNames[] = {Str::PetKindKid, Str::PetKindPanda, Str::PetKindRabbit};
            const uint8_t kind = dashboard_pet_kind();
            format_secondary_text(secondary_items,
                                  kDisplaySettingsPetItem,
                                  tr(Str::SettingsPetFmt),
                                  tr(kPetKindNames[kind < kPetKindCount ? kind : 0]));
        }
        format_secondary_text(secondary_items,
                              kDisplaySettingsNewsItem,
                              tr(Str::SettingsNewsFmt),
                              news_source_name(news_source_select(language_get() == Language::kJa,
                                                                  dashboard_news_alt_source())));
    } else {
        format_secondary_text(secondary_items,
                              kSystemSettingsOfflineItem,
                              tr(Str::SettingsOfflineFmt),
                              offline_mode_enabled_load() ? tr(Str::CommonOn)
                                                          : tr(Str::CommonOff));
        set_secondary_text(secondary_items,
                           kSystemSettingsNetworkDiagItem,
                           tr(Str::SettingsNetworkDiag));
        set_secondary_text(secondary_items,
                           kSystemSettingsFactoryResetItem,
                           settings_confirmation_pending(SettingsConfirmation::kFactoryReset)
                               ? tr(Str::SettingsResetConfirm)
                               : tr(Str::SettingsFactoryReset));
        set_secondary_text(secondary_items,
                           kSystemSettingsInfoItem,
                           tr(Str::SettingsAbout));
        set_secondary_text(secondary_items,
                           kSystemSettingsOtaItem,
                           tr(Str::SettingsCheckUpdate));
        set_secondary_text(secondary_items,
                           kSystemSettingsReconfigureItem,
                           tr(Str::SettingsReconfigure));
    }
}
