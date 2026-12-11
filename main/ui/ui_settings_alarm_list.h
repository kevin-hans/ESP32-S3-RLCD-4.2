// 为设置页的闹钟列表提供一份来自闹钟服务的最新快照（仅限 UI 任务使用）。
#pragma once

#include "alarm_menu_policy.h"

// 重新读取闹钟和倒计时并返回内部缓冲区的引用。渲染和按键处理都在 UI 任务里，共用同一份。
const AlarmMenuModel &settings_alarm_menu_refresh();
