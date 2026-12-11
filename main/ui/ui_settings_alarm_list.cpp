// 保存设置页闹钟列表使用的快照，放在外部 RAM，避免占用 UI 任务栈。
#include "ui_settings_alarm_list.h"

#include "alarm_services.h"

#include <esp_attr.h>

namespace {
EXT_RAM_BSS_ATTR AlarmMenuModel s_model;
} // namespace

const AlarmMenuModel &settings_alarm_menu_refresh()
{
    if (!alarm_list_snapshot(&s_model.alarms)) {
        alarm_list_init(&s_model.alarms);
    }
    int64_t now_us = 0;
    if (!countdown_list_snapshot(&s_model.countdowns, &now_us)) {
        countdown_list_init(&s_model.countdowns);
    }
    return s_model;
}
