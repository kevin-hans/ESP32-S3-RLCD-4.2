// 声明天气时钟页“信息看板”的轮播与优先级决策：给定当前数据概况，决定左右区域显示什么，纯逻辑。
#pragma once

#include <stdint.h>

inline constexpr int kDashDwellSec = 8;          // 每页停留
inline constexpr int kDashRowsPerPage = 4;
inline constexpr int kDashCountdownLastSec = 60; // 倒计时最后一分钟
inline constexpr int kDashAlarmSoonMin = 60;    // 闹钟离响铃不到这么久时，左侧让位给闹钟

enum class DashAlertLevel : uint8_t { kNone, kMinor, kSevere }; // 蓝/黄 -> 顶部条；橙/红 -> 占左半屏

enum class DashLeftMode : uint8_t {
    kNextAlarm,     // 下一个闹钟 + 倒计时小标签
    kTodoFocus,     // 待办：未完成数量 + 最紧要的一条
    kDaysFocus,     // 最近的倒数日
    kNoAlarm,       // 没有闹钟：提示
    kCountdownLast, // 倒计时最后一分钟，放大显示
    kAlert,         // 橙/红预警
    kNoTime,        // 时间未校准：日历功能暂停
};

enum class DashRightMode : uint8_t {
    kTodo,
    kDays,
    kQuotes,
    kUpcoming, // 即将到来的闹钟/倒计时列表（没有其他内容时的兜底，也是简洁模式）
    kNote,     // 整框接管：语音便签
    kNews,     // 整框接管：新闻
};

struct DashInput {
    int64_t now = 0;
    bool time_valid = true;
    bool simple_mode = false;
    // 左侧
    bool has_next_alarm = false;
    int countdown_count = 0;
    int shortest_countdown_sec = 0; // 剩余最短的倒计时（秒），无倒计时时为 0
    int next_alarm_minutes = 0;     // 下一个闹钟还有多少分钟（has_next_alarm 为真时有效）
    int todo_undone = 0;            // 未完成待办数
    DashAlertLevel alert = DashAlertLevel::kNone;
    // 右侧列表
    int todo_pages = 0;   // 0 = 没有待办
    int days_pages = 0;
    int quote_pages = 0;
    int upcoming_rows = 0;
    // 接管
    bool note_visible = false;
    bool note_pinned = false;
    bool note_unread = false;
    bool news_enabled = false;
    int news_count = 0;
    // 底部
    bool world_clock_enabled = true;
    int dwell_sec = kDashDwellSec;
};

struct DashPlan {
    DashLeftMode left = DashLeftMode::kNextAlarm;
    DashRightMode right = DashRightMode::kUpcoming;
    int right_page = 0;
    bool alert_strip = false;   // 蓝/黄预警：顶部条
    bool takeover = false;      // 右侧是否整框接管（占满左右）
    bool bottom_world = false;  // 底部中栏：false=三日预报，true=世界时钟
    bool note_icon = false;     // 页眉 ✎
    int cycle_slots = 1;        // 本轮轮播共几页（便于测试）

    bool operator==(const DashPlan &o) const
    {
        return left == o.left && right == o.right && right_page == o.right_page && alert_strip == o.alert_strip &&
               takeover == o.takeover && bottom_world == o.bottom_world && note_icon == o.note_icon;
    }
    bool operator!=(const DashPlan &o) const { return !(*this == o); }
};

DashPlan dashboard_decide(const DashInput &input);
