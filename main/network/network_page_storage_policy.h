// 定义工作页 NVS 版本迁移使用的纯计算规则。
#pragma once

#include "work_page_ids.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace network_page_storage {
// v4：6 页（到历史页）；v5：7 页（加小智页）；v6：8 页（加信息页，默认排在首页后面）。
inline constexpr size_t kLegacyV4WorkPageCount = kWorkPageHistory + 1;
inline constexpr size_t kLegacyV5WorkPageCount = kWorkPageXiaozhiAI + 1;
inline constexpr uint8_t kLegacyV4KnownPageMask =
    static_cast<uint8_t>((1U << kLegacyV4WorkPageCount) - 1U);
inline constexpr uint8_t kLegacyV5KnownPageMask =
    static_cast<uint8_t>((1U << kLegacyV5WorkPageCount) - 1U);
inline constexpr uint8_t kCurrentKnownPageMask =
    static_cast<uint8_t>((1U << kWorkPageCount) - 1U);

constexpr uint8_t migrate_v4_page_mask(uint8_t legacy_mask)
{
    return static_cast<uint8_t>(legacy_mask | (1U << kWorkPageXiaozhiAI));
}

// v5 -> v6：新增的信息页默认开启。
constexpr uint8_t migrate_v5_page_mask(uint8_t legacy_mask)
{
    return static_cast<uint8_t>(legacy_mask | (1U << kWorkPageInfo));
}

// v4 顺序（6 项）补上小智页，得到 v5 顺序（7 项）。
inline bool migrate_v4_page_order(const uint8_t *legacy_order,
                                  size_t legacy_order_size,
                                  uint8_t *v5_order,
                                  size_t v5_order_size)
{
    if (!legacy_order || legacy_order_size != kLegacyV4WorkPageCount ||
        !v5_order || v5_order_size != kLegacyV5WorkPageCount) {
        return false;
    }
    memcpy(v5_order, legacy_order, legacy_order_size);
    v5_order[kWorkPageXiaozhiAI] = kWorkPageXiaozhiAI;
    return true;
}

// v5 顺序（7 项）把信息页插到第 2 位（首页之后），得到当前顺序（8 项）。
inline bool migrate_v5_page_order(const uint8_t *legacy_order,
                                  size_t legacy_order_size,
                                  uint8_t *current_order,
                                  size_t current_order_size)
{
    if (!legacy_order || legacy_order_size != kLegacyV5WorkPageCount ||
        !current_order || current_order_size != kWorkPageCount) {
        return false;
    }
    current_order[0] = legacy_order[0];
    current_order[1] = kWorkPageInfo;
    memcpy(current_order + 2, legacy_order + 1, legacy_order_size - 1);
    return true;
}

static_assert(kWorkPageXiaozhiAI == static_cast<int>(kLegacyV4WorkPageCount),
              "v5 migration expects Xiaozhi AI after every v4 page");
static_assert(kWorkPageInfo == static_cast<int>(kLegacyV5WorkPageCount),
              "v6 migration expects the info page after every v5 page");
static_assert(kWorkPageCount == kWorkPageInfo + 1,
              "v6 migration expects the info page to be the final work page");
static_assert((kLegacyV4KnownPageMask & (1U << kWorkPageXiaozhiAI)) == 0,
              "v4 mask must not contain the Xiaozhi AI page");
static_assert((kLegacyV5KnownPageMask & (1U << kWorkPageInfo)) == 0,
              "v5 mask must not contain the info page");
} // namespace network_page_storage
