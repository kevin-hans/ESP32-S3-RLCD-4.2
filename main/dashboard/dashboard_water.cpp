// 实现喝水提醒与饮水计数规则。
#include "dashboard_water.h"

#include "dashboard_date.h"

bool water_roll_day(WaterState *state, uint32_t today)
{
    if (!state || state->date == today) {
        return false;
    }
    *state = WaterState{};
    state->date = today;
    return true;
}

bool water_log_cup(WaterState *state, uint32_t today, int64_t now)
{
    if (!state || today == 0) {
        return false;
    }
    water_roll_day(state, today);
    if (state->cups >= kWaterDailyCups) {
        return false;
    }
    ++state->cups;
    state->last_log_epoch = now;
    return true;
}

bool water_undo(WaterState *state, int64_t now)
{
    if (!state || state->cups == 0 || state->last_log_epoch == 0 ||
        now - state->last_log_epoch > kWaterUndoWindowSec || now < state->last_log_epoch) {
        return false;
    }
    --state->cups;
    state->last_log_epoch = 0;
    return true;
}

bool water_reminder_due(const WaterState &state, int64_t now, int local_hour, int local_minute)
{
    (void)local_minute;
    if (state.cups >= kWaterDailyCups || local_hour < kWaterRemindStartHour || local_hour >= kWaterRemindEndHour) {
        return false;
    }
    const int64_t last = state.last_log_epoch > state.last_remind_epoch ? state.last_log_epoch : state.last_remind_epoch;
    if (last == 0) {
        return true; // 今天还没有任何记录：进入提醒时段就提醒
    }
    return now - last >= kWaterRemindIntervalSec;
}

void water_mark_reminded(WaterState *state, int64_t now)
{
    if (state) {
        state->last_remind_epoch = now;
    }
}

bool water_is_thirsty(const WaterState &state, int64_t now, int local_hour)
{
    if (state.cups >= kWaterDailyCups || local_hour < kWaterRemindStartHour || local_hour >= kWaterRemindEndHour) {
        return false;
    }
    const int64_t last = state.last_log_epoch;
    return last == 0 ? true : now - last >= kWaterThirstySec;
}

uint32_t water_pack(const WaterState &state)
{
    return state.date * 16u + (state.cups > kWaterDailyCups ? kWaterDailyCups : state.cups);
}

bool water_unpack(uint32_t packed, WaterState *out)
{
    const uint32_t date = packed / 16u;
    const uint32_t cups = packed % 16u;
    if (!out || !civil_date_unpack(date, nullptr) || cups > kWaterDailyCups) {
        return false;
    }
    *out = WaterState{};
    out->date = date;
    out->cups = static_cast<uint8_t>(cups);
    return true;
}
