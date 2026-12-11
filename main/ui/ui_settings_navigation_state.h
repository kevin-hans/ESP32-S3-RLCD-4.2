// 声明设置页导航状态的单原子完整快照。
#pragma once

struct SettingsNavigationSnapshot {
    bool focus_secondary = false;
    bool page_toggle_mode = false;
    bool page_order_mode = false;
    bool alarm_list_mode = false; // 显示 > 闹钟：设备端闹钟列表
    int primary_selection = 0;
    int selection = 0;
    int page_order_selection = 0;
};

SettingsNavigationSnapshot settings_navigation_snapshot();
void settings_navigation_store(const SettingsNavigationSnapshot &state);
