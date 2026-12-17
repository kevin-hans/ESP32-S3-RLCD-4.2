// 声明看板设置（世界时钟城市、宠物名、简洁模式、新闻开关）及其 blob 编解码，纯逻辑。
#pragma once

#include "world_clock.h"

#include <stddef.h>
#include <stdint.h>

inline constexpr uint8_t kDashConfigCodecVersion = 1;
inline constexpr size_t kPetNameMaxBytes = 12; // 4 个汉字
inline constexpr size_t kDashConfigMaxBytes = 1 + kWorldClockSlots + 1 + 1 + kPetNameMaxBytes;

struct DashboardConfig {
    uint8_t world_ids[kWorldClockSlots] = {1, 6, 8};
    bool simple_mode = false;
    bool news_enabled = true; // 新闻默认开启（可在设置 > 显示 里关闭）
    uint8_t pet_kind = 0;         // 首页小人造型：0 小朋友 / 1 熊猫 / 2 兔子
    bool news_alt_source = false; // 日语时用第二个新闻源（Yahoo!）；中文忽略
    char pet_name[kPetNameMaxBytes + 1] = {};
};

// 默认配置（宠物名由调用方按语言填，这里留空表示“用默认名”）。
inline constexpr uint8_t kPetKindCount = 3;

DashboardConfig dashboard_config_default();
bool dashboard_config_valid(const DashboardConfig &config);
size_t dashboard_config_encode(const DashboardConfig &config, uint8_t *out, size_t capacity);
bool dashboard_config_decode(const uint8_t *data, size_t length, DashboardConfig *out);
