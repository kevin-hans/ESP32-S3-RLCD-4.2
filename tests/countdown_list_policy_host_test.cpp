// 验证倒计时列表：并行上限、到期收集顺序、等待计算和 id 分配。
#include "countdown_list_policy.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

namespace {

constexpr int64_t kSecond = 1000000;

void test_add_and_limits()
{
    CountdownList list;
    countdown_list_init(&list);
    const int64_t now = 5 * kSecond;
    CountdownAddResult a = countdown_list_add(&list, now, 60, "煮面");
    CountdownAddResult b = countdown_list_add(&list, now, 600, "");
    assert(a.status == CountdownAddStatus::kAdded && b.status == CountdownAddStatus::kAdded);
    assert(a.id != b.id && list.count == 2);
    const CountdownEntry *entry = countdown_list_find(list, a.id);
    assert(entry && entry->total_ms == 60000 && entry->deadline_us == now + 60 * kSecond);
    assert(strcmp(entry->label, "煮面") == 0);

    // 相同时长可以并行存在（不去重，这与闹钟不同）。
    assert(countdown_list_add(&list, now, 60, "").status == CountdownAddStatus::kAdded);
    assert(countdown_list_add(&list, now, 90, "").status == CountdownAddStatus::kAdded);
    assert(list.count == kCountdownMaxCount);
    assert(countdown_list_add(&list, now, 30, "").status == CountdownAddStatus::kListFull);

    CountdownList other;
    countdown_list_init(&other);
    assert(countdown_list_add(&other, now, 0, "").status == CountdownAddStatus::kInvalid);
    assert(countdown_list_add(&other, now, kCountdownMaxSeconds + 1, "").status ==
           CountdownAddStatus::kInvalid);
    assert(countdown_list_add(&other, now, kCountdownMaxSeconds, "").status ==
           CountdownAddStatus::kAdded);
    assert(countdown_list_add(nullptr, now, 5, "").status == CountdownAddStatus::kInvalid);
}

void test_cancel_and_clear()
{
    CountdownList list;
    countdown_list_init(&list);
    const uint8_t a = countdown_list_add(&list, 0, 10, "").id;
    const uint8_t b = countdown_list_add(&list, 0, 20, "").id;
    const uint8_t c = countdown_list_add(&list, 0, 30, "").id;
    assert(countdown_list_cancel(&list, b));
    assert(list.count == 2 && countdown_list_find(list, b) == nullptr);
    assert(list.entries[0].id == a && list.entries[1].id == c);
    assert(!countdown_list_cancel(&list, b));
    assert(list.entries[2].id == 0); // 被移除的槽位清零

    const uint8_t next = list.next_id;
    countdown_list_clear(&list);
    assert(list.count == 0 && list.next_id == next);
}

void test_expiry_order_and_removal()
{
    CountdownList list;
    countdown_list_init(&list);
    countdown_list_add(&list, 0, 30, "第三");
    countdown_list_add(&list, 0, 10, "第一");
    countdown_list_add(&list, 0, 20, "第二");
    countdown_list_add(&list, 0, 100, "未到期");

    CountdownEntry out[kCountdownMaxCount];
    assert(countdown_list_take_expired(&list, 9 * kSecond, out, kCountdownMaxCount) == 0);
    assert(list.count == 4);

    // 刚好到期（<=）算到期；按到期先后排序，而不是按添加顺序。
    const int taken = countdown_list_take_expired(&list, 30 * kSecond, out, kCountdownMaxCount);
    assert(taken == 3);
    assert(strcmp(out[0].label, "第一") == 0);
    assert(strcmp(out[1].label, "第二") == 0);
    assert(strcmp(out[2].label, "第三") == 0);
    assert(list.count == 1 && strcmp(list.entries[0].label, "未到期") == 0);
    // 已取走的不会再次到期。
    assert(countdown_list_take_expired(&list, 30 * kSecond, out, kCountdownMaxCount) == 0);

    // 容量不足时只取容量内的，其余留在列表里等下一轮。
    CountdownList many;
    countdown_list_init(&many);
    for (int i = 0; i < 4; ++i) {
        countdown_list_add(&many, 0, 5 + i, "");
    }
    CountdownEntry two[2];
    assert(countdown_list_take_expired(&many, 100 * kSecond, two, 2) == 2);
    assert(many.count == 2);
    assert(countdown_list_take_expired(&many, 100 * kSecond, two, 2) == 2);
    assert(many.count == 0);
    assert(countdown_list_take_expired(nullptr, 0, two, 2) == 0);
    assert(countdown_list_take_expired(&many, 0, nullptr, 2) == 0);
}

void test_wait_and_remaining()
{
    CountdownList list;
    countdown_list_init(&list);
    assert(countdown_list_next_wait_ms(list, 0) == -1);

    countdown_list_add(&list, 0, 60, "");
    countdown_list_add(&list, 0, 10, "");
    assert(countdown_list_next_wait_ms(list, 0) == 10000);
    assert(countdown_list_next_wait_ms(list, 4 * kSecond) == 6000);
    // 向上取整到毫秒：剩余 1500us → 2ms，不能提前醒来。
    assert(countdown_list_next_wait_ms(list, 10 * kSecond - 1500) == 2);
    // 已到期 → 0（立刻处理），而不是负数或“没有”。
    assert(countdown_list_next_wait_ms(list, 10 * kSecond) == 0);
    assert(countdown_list_next_wait_ms(list, 20 * kSecond) == 0);

    const CountdownEntry &entry = list.entries[1];
    assert(countdown_remaining_ms(entry, 0) == 10000);
    assert(countdown_remaining_ms(entry, 9 * kSecond + 500000) == 500);
    assert(countdown_remaining_ms(entry, 10 * kSecond) == 0);
    assert(countdown_remaining_ms(entry, 99 * kSecond) == 0);
}

void test_ids()
{
    CountdownList list;
    countdown_list_init(&list);
    list.next_id = 254;
    bool seen[256] = {};
    for (int round = 0; round < 12; ++round) {
        const CountdownAddResult r = countdown_list_add(&list, 0, 10, "");
        assert(r.status == CountdownAddStatus::kAdded && r.id != 0);
        assert(!seen[r.id] || round >= 4); // 在同时存活的范围内不重复
        seen[r.id] = true;
        // 总是取消最早的一个，保持不满。
        countdown_list_cancel(&list, list.entries[0].id);
    }
    assert(seen[254] && seen[255] && seen[1] && !seen[0]);
}

} // namespace

int main()
{
    test_add_and_limits();
    test_cancel_and_clear();
    test_expiry_order_and_removal();
    test_wait_and_remaining();
    test_ids();
    puts("countdown_list_policy_host_test: ok");
    return 0;
}
