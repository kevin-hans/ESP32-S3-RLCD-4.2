// 实现倒计时列表的增删、到期收集和下次等待计算。
#include "countdown_list_policy.h"

#include "alarm_list_policy.h"

#include <string.h>

namespace {
constexpr int64_t kUsPerSecond = 1000000;
constexpr int64_t kUsPerMs = 1000;

bool id_in_use(const CountdownList &list, uint8_t id)
{
    for (int i = 0; i < list.count; ++i) {
        if (list.entries[i].id == id) {
            return true;
        }
    }
    return false;
}

uint8_t allocate_id(CountdownList *list)
{
    uint8_t candidate = list->next_id == 0 ? 1 : list->next_id;
    for (int attempts = 0; attempts < 255; ++attempts) {
        if (!id_in_use(*list, candidate)) {
            list->next_id = static_cast<uint8_t>(candidate == 255 ? 1 : candidate + 1);
            return candidate;
        }
        candidate = static_cast<uint8_t>(candidate == 255 ? 1 : candidate + 1);
    }
    return 0;
}

void remove_index(CountdownList *list, int index)
{
    for (int i = index; i + 1 < list->count; ++i) {
        list->entries[i] = list->entries[i + 1];
    }
    --list->count;
    memset(&list->entries[list->count], 0, sizeof(list->entries[list->count]));
}
} // namespace

void countdown_list_init(CountdownList *list)
{
    if (!list) {
        return;
    }
    memset(list, 0, sizeof(*list));
    list->next_id = 1;
}

CountdownAddResult countdown_list_add(CountdownList *list,
                                      int64_t now_us,
                                      uint32_t duration_seconds,
                                      const char *label)
{
    CountdownAddResult result;
    if (!list || duration_seconds == 0 || duration_seconds > kCountdownMaxSeconds ||
        list->count > kCountdownMaxCount) {
        return result;
    }
    if (list->count >= kCountdownMaxCount) {
        result.status = CountdownAddStatus::kListFull;
        return result;
    }
    const uint8_t id = allocate_id(list);
    if (id == 0) {
        return result;
    }
    CountdownEntry &entry = list->entries[list->count];
    memset(&entry, 0, sizeof(entry));
    entry.id = id;
    entry.total_ms = duration_seconds * 1000U;
    entry.deadline_us = now_us + static_cast<int64_t>(duration_seconds) * kUsPerSecond;
    alarm_label_sanitize(label, entry.label, sizeof(entry.label));
    ++list->count;
    result.status = CountdownAddStatus::kAdded;
    result.id = id;
    return result;
}

bool countdown_list_cancel(CountdownList *list, uint8_t id)
{
    if (!list) {
        return false;
    }
    for (int i = 0; i < list->count; ++i) {
        if (list->entries[i].id == id) {
            remove_index(list, i);
            return true;
        }
    }
    return false;
}

void countdown_list_clear(CountdownList *list)
{
    if (!list) {
        return;
    }
    const uint8_t next_id = list->next_id;
    countdown_list_init(list);
    list->next_id = next_id == 0 ? 1 : next_id;
}

int countdown_list_take_expired(CountdownList *list,
                                int64_t now_us,
                                CountdownEntry *out,
                                size_t capacity)
{
    if (!list || !out) {
        return 0;
    }
    int taken = 0;
    // 先收集全部已到期的条目，再按到期先后排序，最后移除。
    for (int i = 0; i < list->count && static_cast<size_t>(taken) < capacity;) {
        if (list->entries[i].deadline_us <= now_us) {
            out[taken++] = list->entries[i];
            remove_index(list, i);
        } else {
            ++i;
        }
    }
    for (int i = 1; i < taken; ++i) {
        const CountdownEntry key = out[i];
        int j = i - 1;
        while (j >= 0 && out[j].deadline_us > key.deadline_us) {
            out[j + 1] = out[j];
            --j;
        }
        out[j + 1] = key;
    }
    return taken;
}

int64_t countdown_list_next_wait_ms(const CountdownList &list, int64_t now_us)
{
    bool found = false;
    int64_t best_us = 0;
    for (int i = 0; i < list.count && i < kCountdownMaxCount; ++i) {
        const int64_t remaining_us = list.entries[i].deadline_us - now_us;
        if (!found || remaining_us < best_us) {
            best_us = remaining_us;
            found = true;
        }
    }
    if (!found) {
        return -1;
    }
    if (best_us <= 0) {
        return 0; // 已到期
    }
    // 向上取整到毫秒，避免提前 1ms 醒来后又因“未到期”空转一圈。
    return (best_us + kUsPerMs - 1) / kUsPerMs;
}

uint32_t countdown_remaining_ms(const CountdownEntry &entry, int64_t now_us)
{
    const int64_t remaining_us = entry.deadline_us - now_us;
    if (remaining_us <= 0) {
        return 0;
    }
    const int64_t ms = (remaining_us + kUsPerMs - 1) / kUsPerMs;
    return ms > UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(ms);
}

const CountdownEntry *countdown_list_find(const CountdownList &list, uint8_t id)
{
    for (int i = 0; i < list.count && i < kCountdownMaxCount; ++i) {
        if (list.entries[i].id == id) {
            return &list.entries[i];
        }
    }
    return nullptr;
}
