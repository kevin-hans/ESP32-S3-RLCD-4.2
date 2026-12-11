// 声明闹钟列表、倒计时列表和响铃信息在同一把锁下的一致状态；时间由调用方注入，便于主机测试。
#pragma once

#include "alarm_services.h"

#include <stdint.h>

// 本轮到点的提醒汇总。
struct AlarmDueBatch {
    int alarm_count = 0;
    int countdown_count = 0;
    bool list_changed = false; // 有单次闹钟被停用，需要持久化
    AlarmRingInfo ring = {};

    bool any() const { return alarm_count > 0 || countdown_count > 0; }
};

bool alarm_runtime_state_init();

bool alarm_runtime_snapshot(AlarmSnapshot *out);
bool alarm_runtime_is_enabled();
bool alarm_runtime_ring_info(AlarmRingInfo *out);
bool alarm_runtime_list_copy(AlarmList *out);
bool alarm_runtime_countdown_copy(CountdownList *out);

// 用持久化读出的列表初始化（fired_stamp 保持 kAlarmStampNever，等时间可信后上膛）。
bool alarm_runtime_list_replace(const AlarmList &list);
bool alarm_runtime_list_add(int hour,
                            int minute,
                            uint8_t weekday_mask,
                            const char *label,
                            int32_t armed_stamp,
                            AlarmAddResult *result);
bool alarm_runtime_list_remove(uint8_t id);
bool alarm_runtime_list_set_enabled(uint8_t id, bool enabled, int32_t armed_stamp);
// 以下两个返回受影响的条数；锁不可用时返回 -1。
int alarm_runtime_list_remove_all();
int alarm_runtime_list_disable_all();
bool alarm_runtime_list_arm_unarmed(int32_t now_stamp);

bool alarm_runtime_countdown_add(int64_t now_us,
                                 uint32_t duration_seconds,
                                 const char *label,
                                 CountdownAddResult *result);
bool alarm_runtime_countdown_cancel(uint8_t id);
int alarm_runtime_countdown_cancel_all();

// 原子地：收集到点的闹钟（标记已处理，单次闹钟停用）和到期的倒计时（移除），
// 并拼出弹层内容。clock 为空表示墙上时间不可信，此时只处理倒计时。
bool alarm_runtime_take_due(const AlarmLocalClock *clock, int64_t now_us, AlarmDueBatch *out);
// 距离下一个提醒的毫秒数；没有任何可等待的提醒时返回 -1。
int64_t alarm_runtime_next_wait_ms(const AlarmLocalClock *clock, int64_t now_us);
bool alarm_runtime_targets_minute_after(const AlarmLocalClock &clock, uint32_t delay_ms);

bool alarm_runtime_ring_begin(const AlarmRingInfo &info);
bool alarm_runtime_ring_end();
