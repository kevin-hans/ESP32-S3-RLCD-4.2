// 声明设置页菜单数量、确认状态和 KEY 导航接口。
#pragma once

#include "ui_settings_contract.h"
#include "ui_settings_navigation_state.h"

int settings_secondary_count(int primary);
int clamp_settings_primary(int primary);
int clamp_settings_secondary(int primary, int selected);
int clamp_settings_selection_for_mode(int primary, int selected, bool page_toggle_mode);
// 按当前所处的子模式（页面开关/闹钟列表/普通二级菜单）限制选择范围。
int clamp_settings_navigation_selection(const SettingsNavigationSnapshot &navigation);
// 设备端闹钟列表的总行数（闹钟 + 倒计时 + 清空，或一行占位）。
int settings_alarm_list_row_count();
void reset_settings_confirmation();
void reset_settings_navigation_state();
void enter_settings_primary_navigation();
void enter_settings_system_item_navigation(int selection);
void handle_settings_key_short();
void handle_settings_key_long();
