// 生成闹钟/倒计时响铃弹层的文字内容；不依赖 LVGL，可在主机侧直接测试。
#include "ui_alarm_overlay.h"
#include "i18n.h"

#include "alarm_services.h"

#include <stdio.h>

void alarm_overlay_format(const AlarmRingInfo &info, AlarmOverlayText *out)
{
    if (!out) {
        return;
    }
    *out = {};
    if (!info.countdown) {
        snprintf(out->title, sizeof(out->title), tr(Str::AlarmOverlayAlarm));
        snprintf(out->big, sizeof(out->big), "%02d:%02d", info.hour % 24, info.minute % 60);
        return;
    }
    snprintf(out->title, sizeof(out->title), tr(Str::AlarmOverlayCountdownEnd));
    const uint32_t total = info.countdown_total_seconds;
    const uint32_t hours = total / 3600U;
    const uint32_t minutes = (total % 3600U) / 60U;
    const uint32_t seconds = total % 60U;
    if (hours > 0) {
        snprintf(out->big, sizeof(out->big), "%lu:%02lu:%02lu", static_cast<unsigned long>(hours),
                 static_cast<unsigned long>(minutes), static_cast<unsigned long>(seconds));
        snprintf(out->detail, sizeof(out->detail), tr(Str::AlarmOverlayTotalHM),
                 static_cast<unsigned long>(hours), static_cast<unsigned long>(minutes));
    } else {
        snprintf(out->big, sizeof(out->big), "%lu:%02lu", static_cast<unsigned long>(minutes),
                 static_cast<unsigned long>(seconds));
        if (seconds == 0) {
            snprintf(out->detail, sizeof(out->detail), tr(Str::AlarmOverlayTotalM),
                     static_cast<unsigned long>(minutes));
        } else if (minutes == 0) {
            snprintf(out->detail, sizeof(out->detail), tr(Str::AlarmOverlayTotalS),
                     static_cast<unsigned long>(seconds));
        } else {
            snprintf(out->detail, sizeof(out->detail), tr(Str::AlarmOverlayTotalMS),
                     static_cast<unsigned long>(minutes), static_cast<unsigned long>(seconds));
        }
    }
}
