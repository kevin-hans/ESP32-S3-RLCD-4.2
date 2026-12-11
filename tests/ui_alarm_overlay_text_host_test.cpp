// 验证响铃弹层文字：闹钟时间、倒计时时长的各种写法，以及缓冲区不会被撑破。
#include "ui_alarm_overlay.h"

#include "alarm_services.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

namespace {
AlarmOverlayText format_countdown(uint32_t seconds)
{
    AlarmRingInfo info = {};
    info.ringing = true;
    info.countdown = true;
    info.countdown_total_seconds = seconds;
    AlarmOverlayText text;
    alarm_overlay_format(info, &text);
    return text;
}
} // namespace

int main()
{
    AlarmRingInfo alarm = {};
    alarm.ringing = true;
    alarm.hour = 7;
    alarm.minute = 5;
    AlarmOverlayText text;
    alarm_overlay_format(alarm, &text);
    assert(strcmp(text.title, "闹钟") == 0);
    assert(strcmp(text.big, "07:05") == 0);
    assert(text.detail[0] == '\0'); // 闹钟没有说明行，界面会收起这一行

    text = format_countdown(600);
    assert(strcmp(text.title, "倒计时结束") == 0);
    assert(strcmp(text.big, "10:00") == 0 && strcmp(text.detail, "共 10 分钟") == 0);
    text = format_countdown(45);
    assert(strcmp(text.big, "0:45") == 0 && strcmp(text.detail, "共 45 秒") == 0);
    text = format_countdown(90);
    assert(strcmp(text.big, "1:30") == 0 && strcmp(text.detail, "共 1 分 30 秒") == 0);
    text = format_countdown(3600);
    assert(strcmp(text.big, "1:00:00") == 0 && strcmp(text.detail, "共 1 小时 0 分钟") == 0);
    text = format_countdown(7 * 24 * 3600); // 最大 7 天：不能撑破 big 缓冲区
    assert(strcmp(text.big, "168:00:00") == 0);
    assert(strlen(text.big) < sizeof(text.big) && strlen(text.detail) < sizeof(text.detail));
    // 越界的小时分钟不会产生超长文本。
    alarm.hour = 99;
    alarm.minute = 99;
    alarm_overlay_format(alarm, &text);
    assert(strlen(text.big) == 5);
    alarm_overlay_format(alarm, nullptr); // 空指针安全
    puts("ui_alarm_overlay_text_host_test: ok");
    return 0;
}
