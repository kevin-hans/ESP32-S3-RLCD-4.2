// 设备设置菜单里的闹钟列表：行的组成、分页、文字和各行的开关指示，不依赖界面库。
#pragma once

#include "alarm_model.h"
#include "countdown_list_policy.h"

#include <stddef.h>
#include <stdint.h>

inline constexpr int kAlarmMenuRowsPerPage = 5;

struct AlarmMenuModel {
    AlarmList alarms;
    CountdownList countdowns;
};

enum class AlarmMenuRowKind : uint8_t {
    kNone = 0,
    kAlarm,
    kCountdown,
    kClearAll, // 列表末尾的“清空全部”
    kEmpty,    // 什么都没有时的占位行（只提示，不可操作）
};

struct AlarmMenuRow {
    AlarmMenuRowKind kind = AlarmMenuRowKind::kNone;
    uint8_t id = 0;
    bool dot_visible = false;
    bool dot_on = false;
};

// 行顺序：全部闹钟（按时间）、全部倒计时、“清空全部”。没有任何条目时只有一行占位。
int alarm_menu_row_count(int alarm_count, int countdown_count);
int alarm_menu_row_count(const AlarmMenuModel &model);
AlarmMenuRow alarm_menu_row(const AlarmMenuModel &model, int row);
// 输出整字截断、始终以 NUL 结尾的行文字。
void alarm_menu_row_text(const AlarmMenuModel &model, int row, char *out, size_t out_len);
// 选中行落在第几页（每页 kAlarmMenuRowsPerPage 行），以及该页第一行的行号。
int alarm_menu_page_start(int selection);
// 把选择限制在有效行内；列表缩短后回到第一行。
int alarm_menu_clamp_selection(const AlarmMenuModel &model, int selection);
