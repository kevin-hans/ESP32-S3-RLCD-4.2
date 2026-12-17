// 实现信息看板的轮播与优先级决策。
#include "dashboard_model.h"

namespace {
struct Slot {
    DashRightMode mode;
    int page;
};

int add_pages(Slot *slots, int n, DashRightMode mode, int pages)
{
    for (int p = 0; p < pages && n < 32; ++p) {
        slots[n++] = {mode, p};
    }
    return n;
}
} // namespace

DashPlan dashboard_decide(const DashInput &in)
{
    DashPlan plan;
    const int dwell = in.dwell_sec > 0 ? in.dwell_sec : kDashDwellSec;
    const int64_t tick = in.now > 0 ? in.now / dwell : 0;
    plan.note_icon = in.note_unread;

    // 左侧：时间没校准 > 橙红预警 > 倒计时最后一分钟 > 1 小时内的闹钟 > 待办 > 倒数日 > 更晚的闹钟。
    if (!in.time_valid) {
        plan.left = DashLeftMode::kNoTime;
    } else if (in.alert == DashAlertLevel::kSevere) {
        plan.left = DashLeftMode::kAlert;
    } else if (in.countdown_count > 0 && in.shortest_countdown_sec > 0 &&
               in.shortest_countdown_sec <= kDashCountdownLastSec) {
        plan.left = DashLeftMode::kCountdownLast;
    } else if (in.has_next_alarm && in.next_alarm_minutes <= kDashAlarmSoonMin) {
        plan.left = DashLeftMode::kNextAlarm; // 闹钟快响了：优先显示
    } else if (!in.simple_mode && in.todo_undone > 0) {
        plan.left = DashLeftMode::kTodoFocus;
    } else if (!in.simple_mode && in.days_pages > 0) {
        plan.left = DashLeftMode::kDaysFocus;
    } else if (in.has_next_alarm) {
        plan.left = DashLeftMode::kNextAlarm;
    } else {
        plan.left = DashLeftMode::kNoAlarm;
    }
    plan.alert_strip = in.alert == DashAlertLevel::kMinor && plan.left != DashLeftMode::kNoTime;

    // 底部中栏：每两个停留周期在“三日预报”和“世界时钟”之间切换。
    plan.bottom_world = in.world_clock_enabled && in.time_valid && !in.simple_mode && ((tick / 2) % 2 == 1);

    // 新留言置顶 30 秒：整框接管，但不压过橙红预警（预警优先）。
    const bool can_take_over = in.alert != DashAlertLevel::kSevere && in.time_valid;
    if (in.note_pinned && can_take_over) {
        plan.right = DashRightMode::kNote;
        plan.takeover = true;
        plan.cycle_slots = 1;
        return plan;
    }

    // 轮播序列：待办页 -> 倒数日页 -> 行情页 -> 接管页（便签优先，其次新闻）。
    Slot slots[32];
    int n = 0;
    if (!in.simple_mode) {
        n = add_pages(slots, n, DashRightMode::kTodo, in.todo_pages);
        n = add_pages(slots, n, DashRightMode::kDays, in.days_pages);
        n = add_pages(slots, n, DashRightMode::kQuotes, in.quote_pages);
    }
    if (n == 0 || in.simple_mode) {
        n = 0;
        slots[n++] = {DashRightMode::kUpcoming, 0};
    }
    if (can_take_over && !in.simple_mode) {
        // 便签和新闻各占一个接管页：以前有便签时新闻永远轮不到。
        if (in.note_visible) {
            slots[n++] = {DashRightMode::kNote, 0};
        }
        if (in.news_enabled && in.news_count > 0) {
            slots[n++] = {DashRightMode::kNews, 0};
        }
    }
    plan.cycle_slots = n;
    const Slot &slot = slots[tick % n];
    plan.right = slot.mode;
    plan.right_page = slot.page;
    plan.takeover = slot.mode == DashRightMode::kNote || slot.mode == DashRightMode::kNews;
    return plan;
}
