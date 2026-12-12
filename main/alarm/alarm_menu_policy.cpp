// 实现设备设置菜单里闹钟列表的行模型和文字。
#include "alarm_menu_policy.h"
#include "i18n.h"

#include "alarm_list_policy.h"

#include <stdio.h>
#include <string.h>

namespace {

// 追加整个字符串，放不下就整体放弃，避免出现半个汉字。
bool append_whole(char *out, size_t out_len, size_t *used, const char *text)
{
    const size_t len = strlen(text);
    if (*used + len + 1 > out_len) {
        return false;
    }
    memcpy(out + *used, text, len + 1);
    *used += len;
    return true;
}

void duration_text(uint32_t seconds, char *out, size_t out_len)
{
    const uint32_t hours = seconds / 3600U;
    const uint32_t minutes = (seconds % 3600U) / 60U;
    const uint32_t secs = seconds % 60U;
    if (hours > 0) {
        if (minutes > 0) {
            snprintf(out, out_len, tr(Str::AlarmDurHM), static_cast<unsigned long>(hours),
                     static_cast<unsigned long>(minutes));
        } else {
            snprintf(out, out_len, tr(Str::AlarmDurH), static_cast<unsigned long>(hours));
        }
    } else if (minutes > 0) {
        if (secs > 0) {
            snprintf(out, out_len, tr(Str::AlarmDurMS), static_cast<unsigned long>(minutes),
                     static_cast<unsigned long>(secs));
        } else {
            snprintf(out, out_len, tr(Str::AlarmDurM), static_cast<unsigned long>(minutes));
        }
    } else {
        snprintf(out, out_len, tr(Str::AlarmDurS), static_cast<unsigned long>(secs));
    }
}

// 在 text 后追加 " " + label，label 只放进能完整放下的部分（按字符边界）。
void append_label(char *out, size_t out_len, size_t *used, const char *label)
{
    if (!label || label[0] == '\0') {
        return;
    }
    if (!append_whole(out, out_len, used, " ")) {
        return;
    }
    // 逐个 UTF-8 字符追加；后续字节(10xxxxxx)属于前一个字符。
    const unsigned char *p = reinterpret_cast<const unsigned char *>(label);
    while (*p) {
        size_t char_len = 1;
        while ((p[char_len] & 0xC0U) == 0x80U) {
            ++char_len;
        }
        if (*used + char_len + 1 > out_len) {
            break;
        }
        memcpy(out + *used, p, char_len);
        *used += char_len;
        out[*used] = '\0';
        p += char_len;
    }
}
} // namespace

int alarm_menu_row_count(int alarm_count, int countdown_count)
{
    const int items = (alarm_count > 0 ? alarm_count : 0) + (countdown_count > 0 ? countdown_count : 0);
    return items == 0 ? 1 : items + 1;
}

int alarm_menu_row_count(const AlarmMenuModel &model)
{
    return alarm_menu_row_count(model.alarms.count, model.countdowns.count);
}

AlarmMenuRow alarm_menu_row(const AlarmMenuModel &model, int row)
{
    AlarmMenuRow result;
    if (row < 0 || row >= alarm_menu_row_count(model)) {
        return result;
    }
    const int items = model.alarms.count + model.countdowns.count;
    if (items == 0) {
        result.kind = AlarmMenuRowKind::kEmpty;
        return result;
    }
    if (row < model.alarms.count) {
        const AlarmEntry &entry = model.alarms.entries[row];
        result.kind = AlarmMenuRowKind::kAlarm;
        result.id = entry.id;
        result.dot_visible = true;
        result.dot_on = entry.enabled;
        return result;
    }
    if (row < items) {
        const CountdownEntry &entry = model.countdowns.entries[row - model.alarms.count];
        result.kind = AlarmMenuRowKind::kCountdown;
        result.id = entry.id;
        result.dot_visible = true;
        result.dot_on = true; // 倒计时存在即在运行
        return result;
    }
    result.kind = AlarmMenuRowKind::kClearAll;
    return result;
}

void alarm_menu_row_text(const AlarmMenuModel &model, int row, char *out, size_t out_len)
{
    if (!out || out_len == 0) {
        return;
    }
    out[0] = '\0';
    const AlarmMenuRow info = alarm_menu_row(model, row);
    size_t used = 0;
    switch (info.kind) {
    case AlarmMenuRowKind::kAlarm: {
        const AlarmEntry &entry = model.alarms.entries[row];
        char head[48];
        char repeat[32] = {};
        alarm_repeat_text(entry.weekday_mask, repeat, sizeof(repeat));
        snprintf(head, sizeof(head), "%02d:%02d %s", entry.hour % 24, entry.minute % 60, repeat);
        if (append_whole(out, out_len, &used, head)) {
            append_label(out, out_len, &used, entry.label);
        }
        break;
    }
    case AlarmMenuRowKind::kCountdown: {
        const CountdownEntry &entry = model.countdowns.entries[row - model.alarms.count];
        char duration[32];
        duration_text(entry.total_ms / 1000U, duration, sizeof(duration));
        char head[48];
        snprintf(head, sizeof(head), tr(Str::AlarmCountdownHead), duration);
        if (append_whole(out, out_len, &used, head)) {
            append_label(out, out_len, &used, entry.label);
        }
        break;
    }
    case AlarmMenuRowKind::kClearAll:
        append_whole(out, out_len, &used, tr(Str::AlarmMenuClearAll));
        break;
    case AlarmMenuRowKind::kEmpty:
        append_whole(out, out_len, &used, tr(Str::AlarmMenuEmpty));
        break;
    case AlarmMenuRowKind::kNone:
    default:
        break;
    }
}

int alarm_menu_page_start(int selection)
{
    if (selection < 0) {
        return 0;
    }
    return (selection / kAlarmMenuRowsPerPage) * kAlarmMenuRowsPerPage;
}

int alarm_menu_clamp_selection(const AlarmMenuModel &model, int selection)
{
    return selection >= 0 && selection < alarm_menu_row_count(model) ? selection : 0;
}
