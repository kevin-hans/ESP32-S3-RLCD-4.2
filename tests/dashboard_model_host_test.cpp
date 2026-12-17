// 校验信息看板的轮播序列和优先级。
#include "dashboard_model.h"

#include <assert.h>

namespace {
DashInput base()
{
    DashInput in;
    in.now = 1'800'000'000;
    in.has_next_alarm = true;
    in.todo_pages = 2;
    in.days_pages = 1;
    in.quote_pages = 1;
    in.upcoming_rows = 3;
    return in;
}

// 取 tick 对应的计划（now = tick * dwell）。
DashPlan at(DashInput in, int64_t tick)
{
    in.now = tick * in.dwell_sec;
    return dashboard_decide(in);
}

void test_rotation_order()
{
    DashInput in = base();
    in.note_visible = true;
    const int64_t t0 = 1'000'000; // 对齐 5 的倍数方便推算
    const int64_t start = t0 - t0 % 5;
    // 序列：todo0 todo1 days0 quotes0 note，共 5 页。
    const DashRightMode modes[] = {DashRightMode::kTodo, DashRightMode::kTodo, DashRightMode::kDays,
                                   DashRightMode::kQuotes, DashRightMode::kNote};
    const int pages[] = {0, 1, 0, 0, 0};
    for (int i = 0; i < 10; ++i) {
        const DashPlan p = at(in, start + i);
        assert(p.cycle_slots == 5);
        assert(p.right == modes[i % 5] && p.right_page == pages[i % 5]);
        assert(p.takeover == (i % 5 == 4));
    }
}

void test_takeover_choice()
{
    DashInput in = base();
    in.news_enabled = true;
    in.news_count = 3;
    assert(at(in, 4).cycle_slots == 5); // 没有便签时接管页是新闻
    bool saw_news = false;
    for (int i = 0; i < 5; ++i) {
        saw_news |= at(in, i).right == DashRightMode::kNews;
    }
    assert(saw_news);
    in.note_visible = true; // 便签和新闻各占一个接管页，互不挤掉
    bool saw_note = false;
    bool saw_news_with_note = false;
    for (int i = 0; i < 6; ++i) {
        const DashPlan p = at(in, i);
        saw_note |= p.right == DashRightMode::kNote;
        saw_news_with_note |= p.right == DashRightMode::kNews;
    }
    assert(saw_note && saw_news_with_note);
    in.note_visible = false;
    in.news_count = 0; // 新闻开了但没有标题：不占页
    assert(at(in, 0).cycle_slots == 4);
    in.news_count = 3;
    in.news_enabled = false;
    assert(at(in, 0).cycle_slots == 4);
}

void test_empty_and_simple()
{
    DashInput in = base();
    in.todo_pages = in.days_pages = in.quote_pages = 0;
    const DashPlan p = at(in, 7);
    assert(p.right == DashRightMode::kUpcoming && p.cycle_slots == 1 && !p.takeover);
    DashInput simple = base();
    simple.simple_mode = true;
    simple.note_visible = true;
    simple.news_enabled = true;
    simple.news_count = 2;
    for (int i = 0; i < 6; ++i) {
        const DashPlan s = at(simple, i);
        assert(s.right == DashRightMode::kUpcoming && !s.bottom_world);
    }
}

void test_left_focus_todo_and_days()
{
    DashInput in = base();
    in.next_alarm_minutes = 61; // 闹钟还早：让位给待办
    in.todo_undone = 2;
    assert(at(in, 0).left == DashLeftMode::kTodoFocus);
    in.next_alarm_minutes = 60; // 1 小时内的闹钟优先
    assert(at(in, 0).left == DashLeftMode::kNextAlarm);
    in.next_alarm_minutes = 300;
    in.todo_undone = 0; // 没有待办：显示倒数日
    in.days_pages = 1;
    assert(at(in, 0).left == DashLeftMode::kDaysFocus);
    in.days_pages = 0; // 都没有：回到更晚的闹钟
    assert(at(in, 0).left == DashLeftMode::kNextAlarm);
    in.has_next_alarm = false;
    assert(at(in, 0).left == DashLeftMode::kNoAlarm);
    // 简洁模式只显示闹钟。
    in.has_next_alarm = true;
    in.todo_undone = 3;
    in.days_pages = 1;
    in.simple_mode = true;
    assert(at(in, 0).left == DashLeftMode::kNextAlarm);
    in.simple_mode = false;
    // 倒计时最后一分钟、预警仍压过待办。
    in.countdown_count = 1;
    in.shortest_countdown_sec = 30;
    assert(at(in, 0).left == DashLeftMode::kCountdownLast);
    in.alert = DashAlertLevel::kSevere;
    assert(at(in, 0).left == DashLeftMode::kAlert);
}

void test_left_priority()
{
    DashInput in = base();
    assert(at(in, 0).left == DashLeftMode::kNextAlarm);
    in.has_next_alarm = false;
    in.days_pages = 0; // 有倒数日时左侧会显示倒数日，这里单独验证“什么都没有”
    assert(at(in, 0).left == DashLeftMode::kNoAlarm);
    in.days_pages = 1;
    in.has_next_alarm = true;
    in.countdown_count = 1;
    in.shortest_countdown_sec = 61;
    assert(at(in, 0).left == DashLeftMode::kNextAlarm);
    in.shortest_countdown_sec = 60;
    assert(at(in, 0).left == DashLeftMode::kCountdownLast);
    in.shortest_countdown_sec = 0;
    assert(at(in, 0).left == DashLeftMode::kNextAlarm); // 已到点由闹钟响铃浮层处理
    in.shortest_countdown_sec = 30;
    in.alert = DashAlertLevel::kSevere; // 橙红预警压过倒计时
    assert(at(in, 0).left == DashLeftMode::kAlert);
    in.alert = DashAlertLevel::kMinor; // 蓝黄预警只出现顶部条
    DashPlan minor = at(in, 0);
    assert(minor.left == DashLeftMode::kCountdownLast && minor.alert_strip);
    in.alert = DashAlertLevel::kNone;
    in.time_valid = false;
    DashPlan notime = at(in, 0);
    assert(notime.left == DashLeftMode::kNoTime && !notime.alert_strip && !notime.bottom_world);
}

void test_note_pin_and_alert()
{
    DashInput in = base();
    in.note_visible = true;
    in.note_unread = true;
    in.note_pinned = true;
    for (int i = 0; i < 8; ++i) {
        const DashPlan p = at(in, i);
        assert(p.right == DashRightMode::kNote && p.takeover && p.note_icon);
    }
    in.alert = DashAlertLevel::kSevere; // 橙红预警期间便签不置顶
    const DashPlan a = at(in, 0);
    assert(a.right != DashRightMode::kNote && a.left == DashLeftMode::kAlert && a.note_icon);
    bool any_takeover = false;
    for (int i = 0; i < 8; ++i) {
        any_takeover |= at(in, i).takeover;
    }
    assert(!any_takeover); // 预警期间新闻/便签都不接管
    in.alert = DashAlertLevel::kMinor;
    assert(at(in, 0).right == DashRightMode::kNote); // 蓝黄预警不影响置顶
}

void test_bottom_swap()
{
    DashInput in = base();
    // 每两个周期切一次：tick 0,1 预报；2,3 世界时钟；4,5 预报……
    for (int i = 0; i < 8; ++i) {
    }
    assert(!at(in, 0).bottom_world && !at(in, 1).bottom_world && at(in, 2).bottom_world && at(in, 3).bottom_world &&
           !at(in, 4).bottom_world);
    in.world_clock_enabled = false;
    assert(!at(in, 2).bottom_world);
}

void test_edge_inputs()
{
    DashInput in;
    in.now = 0; // 时间为 0 不能崩
    assert(dashboard_decide(in).cycle_slots >= 1);
    in.now = -5;
    assert(dashboard_decide(in).cycle_slots >= 1);
    in = base();
    in.dwell_sec = 0; // 非法停留时间回退到默认
    assert(dashboard_decide(in).cycle_slots >= 1);
    DashInput big = base();
    big.todo_pages = 100; // 页数过大受上限保护
    assert(dashboard_decide(big).cycle_slots <= 32);
    DashPlan a = dashboard_decide(base());
    DashPlan b = a;
    assert(a == b);
    b.right_page += 1;
    assert(a != b);
}
} // namespace

int main()
{
    test_rotation_order();
    test_takeover_choice();
    test_empty_and_simple();
    test_left_priority();
    test_left_focus_todo_and_days();
    test_note_pin_and_alert();
    test_bottom_swap();
    test_edge_inputs();
    return 0;
}
