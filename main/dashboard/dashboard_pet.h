// 声明桌面宠物（团子）的状态推导：只由外部事件决定，无成长和连续记录，纯逻辑。
#pragma once

#include <stdint.h>

enum class PetMood : uint8_t { kNormal, kHappy, kSleepy, kThirsty, kHot, kFocus };

struct PetInput {
    bool just_cared = false;   // 刚被摸/刚喝完水（调用方在 30 秒内置位）
    bool focusing = false;     // 番茄钟进行中
    bool thirsty = false;
    bool indoor_valid = false;
    int indoor_temp_tenths = 0; // 室内温度，单位 0.1℃
    int local_hour = 12;
    bool time_valid = true;
};

inline constexpr int kPetHotTenths = 300;   // 30.0℃ 起算热
inline constexpr int kPetSleepyStartHour = 23;
inline constexpr int kPetSleepyEndHour = 6;
inline constexpr int kPetCareHoldSec = 30;

// 优先级：开心 > 专注 > 热 > 口渴 > 困 > 普通。时间未校准时不会判困。
PetMood pet_mood(const PetInput &input);
// 宠物名：最多 4 个字符、合法 UTF-8、无控制字符。
bool pet_name_valid(const char *name);
