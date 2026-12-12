// 实现桌面宠物状态推导。
#include "dashboard_pet.h"

#include "dashboard_text.h"

#include <string.h>

PetMood pet_mood(const PetInput &input)
{
    if (input.just_cared) {
        return PetMood::kHappy;
    }
    if (input.focusing) {
        return PetMood::kFocus;
    }
    if (input.indoor_valid && input.indoor_temp_tenths >= kPetHotTenths) {
        return PetMood::kHot;
    }
    if (input.thirsty) {
        return PetMood::kThirsty;
    }
    if (input.time_valid && (input.local_hour >= kPetSleepyStartHour || input.local_hour < kPetSleepyEndHour)) {
        return PetMood::kSleepy;
    }
    return PetMood::kNormal;
}

bool pet_name_valid(const char *name)
{
    char trimmed[64];
    if (!name || strlen(name) >= sizeof(trimmed)) {
        return false;
    }
    dashboard_trim_copy(trimmed, sizeof(trimmed), name);
    const size_t chars = dashboard_utf8_char_count(trimmed);
    return chars >= 1 && chars <= 4 && !dashboard_has_control(trimmed);
}
