// 声明看板的运行期数据仓库：待办、倒数日、便签、喝水、设置。线程安全，变更即持久化。
#pragma once

#include "dashboard_config.h"
#include "dashboard_days.h"
#include "dashboard_note.h"
#include "dashboard_todo.h"
#include "dashboard_water.h"

#include <stdint.h>

struct DashboardData {
    TodoList todo;
    DaysList days;
    NoteState notes[kNoteMaxCount]; // 最新在前，[0] 用于首页轮播
    WaterState water;
    DashboardConfig config;
};

// 当前本地日期和时间；系统时间未校准时 valid=false。
struct DashboardClock {
    bool valid = false;
    int64_t now = 0;
    uint32_t today = 0; // yyyymmdd
    int hour = 0;
    int minute = 0;
    int weekday = 0;    // 0=周日
};
DashboardClock dashboard_clock_now();

bool dashboard_state_init();
void dashboard_state_get(DashboardData *out);
uint32_t dashboard_state_version();

// 每分钟调用：跨天清零喝水、清掉昨天完成的待办、删除已过去的倒数日、让过期便签消失。
void dashboard_state_maintain(const DashboardClock &clock);

TodoAddStatus dashboard_todo_add(const char *text, const char *due_text);
// 标记完成/取消；needle 为空串时对第一条未完成项生效。返回改动的下标，找不到 -1。
int dashboard_todo_set_done(const char *needle, bool done);
int dashboard_todo_remove(const char *needle);

DaysAddStatus dashboard_days_add(const char *name, const char *date_text);
int dashboard_days_remove(const char *needle);

bool dashboard_note_set(const char *text);
void dashboard_note_clear(); // 清空全部留言
void dashboard_note_mark_read();

bool dashboard_water_log_cup();
bool dashboard_water_undo();

bool dashboard_config_update(const DashboardConfig &config);
bool dashboard_set_simple_mode(bool enabled);
bool dashboard_set_news_enabled(bool enabled);
// 新闻开关当前值（联网任务据此决定是否抓取）。
bool dashboard_news_enabled();
// 日语的第二个新闻源（Yahoo!）是否选中。
bool dashboard_news_alt_source();
bool dashboard_set_news_alt_source(bool alt);
bool dashboard_set_pet_name(const char *name);
// 首页小人造型：0 小朋友 / 1 熊猫 / 2 兔子。
uint8_t dashboard_pet_kind();
bool dashboard_set_pet_kind(uint8_t kind);

// 喝水提醒：到点返回 true（调用方负责响一声），之后 60 秒内按 BOOT 记一杯。
bool dashboard_water_reminder_check(const DashboardClock &clock);
// 提醒窗口内的按键：记一杯并关闭窗口，返回是否消费了这次按键。
bool dashboard_water_press_consume();

// 恢复出厂时清空 RAM 和 NVS。
void dashboard_state_factory_reset();
