// 声明喝水提醒与饮水计数：每天 8 杯，整点区间内每 60 分钟提醒一次，纯逻辑。
#pragma once

#include <stdint.h>

inline constexpr int kWaterDailyCups = 8;
inline constexpr int kWaterRemindStartHour = 9;   // 含
inline constexpr int kWaterRemindEndHour = 21;    // 不含
inline constexpr int kWaterRemindIntervalSec = 60 * 60;
inline constexpr int kWaterUndoWindowSec = 10;
inline constexpr int kWaterThirstySec = 2 * 60 * 60;

struct WaterState {
    uint32_t date = 0;            // 计数所属日期 yyyymmdd
    uint8_t cups = 0;
    int64_t last_log_epoch = 0;   // 仅内存：上一次记杯时间
    int64_t last_remind_epoch = 0; // 仅内存：上一次提醒时间
};

// 跨天清零。返回是否发生了清零。
bool water_roll_day(WaterState *state, uint32_t today);
// 记一杯。已满 8 杯或日期不对时返回 false。
bool water_log_cup(WaterState *state, uint32_t today, int64_t now);
// 撤销最近一次记杯（仅限 10 秒内）。
bool water_undo(WaterState *state, int64_t now);
// 是否该提醒：未喝满、在提醒时段内、距上次记杯/提醒已满 60 分钟（当天第一次在 09:00 起）。
bool water_reminder_due(const WaterState &state, int64_t now, int local_hour, int local_minute);
void water_mark_reminded(WaterState *state, int64_t now);
// 提醒时段内且超过 2 小时没喝：宠物表现为口渴。
bool water_is_thirsty(const WaterState &state, int64_t now, int local_hour);

// 持久化：日期和杯数打包进一个 u32（日期 * 16 + 杯数）。
uint32_t water_pack(const WaterState &state);
bool water_unpack(uint32_t packed, WaterState *out);
