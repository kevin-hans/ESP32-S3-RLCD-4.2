// 实现看板设置的校验和编解码。
#include "dashboard_config.h"

#include "dashboard_pet.h"

#include <string.h>

DashboardConfig dashboard_config_default()
{
    DashboardConfig c;
    world_clock_default_ids(c.world_ids);
    return c;
}

bool dashboard_config_valid(const DashboardConfig &config)
{
    if (!world_clock_ids_valid(config.world_ids) || config.pet_kind >= kPetKindCount) {
        return false;
    }
    return config.pet_name[0] == '\0' || pet_name_valid(config.pet_name);
}

size_t dashboard_config_encode(const DashboardConfig &config, uint8_t *out, size_t capacity)
{
    const size_t name_len = strnlen(config.pet_name, sizeof(config.pet_name));
    if (!out || !dashboard_config_valid(config) || name_len > kPetNameMaxBytes || capacity < 1 + kWorldClockSlots + 2 + name_len) {
        return 0;
    }
    size_t pos = 0;
    out[pos++] = kDashConfigCodecVersion;
    for (int i = 0; i < kWorldClockSlots; ++i) {
        out[pos++] = config.world_ids[i];
    }
    out[pos++] = static_cast<uint8_t>((config.simple_mode ? 1 : 0) | (config.news_enabled ? 2 : 0) |
                                    (config.news_alt_source ? 4 : 0) |
                                    (config.pet_kind << 3));
    out[pos++] = static_cast<uint8_t>(name_len);
    memcpy(out + pos, config.pet_name, name_len);
    return pos + name_len;
}

bool dashboard_config_decode(const uint8_t *data, size_t length, DashboardConfig *out)
{
    const size_t header = 1 + kWorldClockSlots + 2;
    if (!data || !out || length < header || data[0] != kDashConfigCodecVersion) {
        return false;
    }
    DashboardConfig parsed;
    for (int i = 0; i < kWorldClockSlots; ++i) {
        parsed.world_ids[i] = data[1 + i];
    }
    const uint8_t flags = data[1 + kWorldClockSlots];
    if ((flags >> 3) >= kPetKindCount || flags > 0x1f) {
        return false;
    }
    parsed.simple_mode = (flags & 1) != 0;
    parsed.news_enabled = (flags & 2) != 0;
    parsed.news_alt_source = (flags & 4) != 0;
    parsed.pet_kind = static_cast<uint8_t>(flags >> 3);
    const size_t name_len = data[header - 1];
    if (name_len > kPetNameMaxBytes || length != header + name_len) {
        return false;
    }
    memcpy(parsed.pet_name, data + header, name_len);
    parsed.pet_name[name_len] = '\0';
    if (!dashboard_config_valid(parsed)) {
        return false;
    }
    *out = parsed;
    return true;
}
