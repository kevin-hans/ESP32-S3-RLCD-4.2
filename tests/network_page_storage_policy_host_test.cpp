// 验证工作页 v4 到 v5 的 mask 与顺序迁移规则。
#include "network_page_storage_policy.h"

#include <cassert>
#include <cstring>

int main()
{
    static_assert(network_page_storage::kLegacyV4KnownPageMask == 0x3f);
    static_assert(network_page_storage::kLegacyV5KnownPageMask == 0x7f);
    static_assert(network_page_storage::kCurrentKnownPageMask == 0xff);
    static_assert(network_page_storage::migrate_v4_page_mask(0x00) == 0x40);
    static_assert(network_page_storage::migrate_v4_page_mask(0x3f) == 0x7f);
    static_assert(network_page_storage::migrate_v5_page_mask(0x00) == 0x80);
    static_assert(network_page_storage::migrate_v5_page_mask(0x7f) == 0xff);
    static_assert(network_page_storage::migrate_v5_page_mask(0x41) == 0xc1);

    // v4（6 项）-> v5（7 项）
    const uint8_t legacy_order[] = {2, 0, 1, 3, 4, 5};
    const uint8_t expected_v5[] = {2, 0, 1, 3, 4, 5, 6};
    uint8_t v5_order[network_page_storage::kLegacyV5WorkPageCount] = {};
    assert(network_page_storage::migrate_v4_page_order(legacy_order, sizeof(legacy_order), v5_order, sizeof(v5_order)));
    assert(memcmp(v5_order, expected_v5, sizeof(expected_v5)) == 0);
    uint8_t untouched5[network_page_storage::kLegacyV5WorkPageCount] = {9, 9, 9, 9, 9, 9, 9};
    assert(!network_page_storage::migrate_v4_page_order(nullptr, sizeof(legacy_order), untouched5, sizeof(untouched5)));
    assert(!network_page_storage::migrate_v4_page_order(legacy_order, sizeof(legacy_order) - 1, untouched5, sizeof(untouched5)));
    assert(!network_page_storage::migrate_v4_page_order(legacy_order, sizeof(legacy_order), untouched5, sizeof(untouched5) - 1));
    for (uint8_t value : untouched5) {
        assert(value == 9);
    }

    // v5（7 项）-> v6（8 项）：信息页(7)插到第 2 位，其余顺延，自定义顺序保持。
    const uint8_t custom_v5[] = {0, 3, 1, 2, 4, 5, 6};
    const uint8_t expected_v6[] = {0, 7, 3, 1, 2, 4, 5, 6};
    uint8_t current_order[kWorkPageCount] = {};
    assert(network_page_storage::migrate_v5_page_order(custom_v5, sizeof(custom_v5), current_order, sizeof(current_order)));
    assert(memcmp(current_order, expected_v6, sizeof(expected_v6)) == 0);
    uint8_t untouched[kWorkPageCount] = {9, 9, 9, 9, 9, 9, 9, 9};
    assert(!network_page_storage::migrate_v5_page_order(nullptr, sizeof(custom_v5), untouched, sizeof(untouched)));
    assert(!network_page_storage::migrate_v5_page_order(custom_v5, sizeof(custom_v5) - 1, untouched, sizeof(untouched)));
    assert(!network_page_storage::migrate_v5_page_order(custom_v5, sizeof(custom_v5), untouched, sizeof(untouched) - 1));
    for (uint8_t value : untouched) {
        assert(value == 9);
    }
    // v4 -> v5 -> v6 连续迁移后每页恰好出现一次。
    uint8_t chained[kWorkPageCount] = {};
    assert(network_page_storage::migrate_v5_page_order(v5_order, sizeof(v5_order), chained, sizeof(chained)));
    bool seen[kWorkPageCount] = {};
    for (uint8_t page : chained) {
        assert(page < kWorkPageCount && !seen[page]);
        seen[page] = true;
    }
    return 0;
}
