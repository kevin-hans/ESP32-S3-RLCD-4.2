// 声明闹钟/倒计时响铃时盖在所有页面之上的提示弹层。
#pragma once

#include <stddef.h>
#include <stdint.h>

// 弹层要显示的文字，由 AlarmRingInfo 纯函数生成，便于在主机侧测试而不依赖 LVGL。
struct AlarmOverlayText {
    char title[24];  // "闹钟" / "倒计时结束"
    char big[16];    // 闹钟为 "07:30"，倒计时为总时长 "10:00" / "1:30:00"
    char detail[40]; // 倒计时的时长说明，例如 "共 10 分钟"；闹钟为空
};

struct AlarmRingInfo;

void alarm_overlay_format(const AlarmRingInfo &info, AlarmOverlayText *out);

// 需持有 LVGL 锁调用。按当前响铃状态显示、更新或隐藏弹层；有画面变化时内部完成刷新，
// 返回 true 表示发生了变化。
bool ui_alarm_overlay_update();
