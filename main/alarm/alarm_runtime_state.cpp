// 在一把静态任务互斥锁下维护闹钟列表、倒计时列表和响铃信息，保证各方读到同一批次的快照。
#include "alarm_runtime_state.h"

#include "scoped_semaphore_lock.h"

#include <atomic>
#include <string.h>

namespace {
constexpr const char *kLabelSeparator = "、";

StaticTaskMutex s_runtime_mutex;
AlarmList s_list = {};
CountdownList s_countdown = {};
AlarmRingInfo s_ring = {};
uint32_t s_version = 1;
std::atomic<bool> s_enabled{false};

// 只追加完整的 label，放不下就整个丢弃，避免把汉字截成半个。
void append_label(char *dst, size_t capacity, const char *label)
{
    if (!label || label[0] == '\0') {
        return;
    }
    const size_t used = strlen(dst);
    const size_t separator_len = used > 0 ? strlen(kLabelSeparator) : 0;
    const size_t label_len = strlen(label);
    if (used + separator_len + label_len + 1 > capacity) {
        return;
    }
    if (separator_len > 0) {
        memcpy(dst + used, kLabelSeparator, separator_len);
    }
    memcpy(dst + used + separator_len, label, label_len + 1);
}

AlarmSnapshot build_snapshot_locked()
{
    AlarmSnapshot snapshot = {};
    snapshot.alarm_count = s_list.count;
    snapshot.enabled_count = static_cast<uint8_t>(alarm_list_enabled_count(s_list));
    snapshot.countdown_count = s_countdown.count;
    snapshot.enabled = snapshot.enabled_count > 0 || snapshot.countdown_count > 0;
    snapshot.ringing = s_ring.ringing;
    snapshot.version = s_version;
    return snapshot;
}

// 每次状态变化后调用：递增版本，并刷新给 UI 轻量读取的原子镜像。
void changed_locked()
{
    ++s_version;
    s_enabled.store(build_snapshot_locked().enabled, std::memory_order_release);
}
} // namespace

bool alarm_runtime_state_init()
{
    if (!s_runtime_mutex.init()) {
        return false;
    }
    ScopedSemaphoreLock lock(s_runtime_mutex);
    if (!lock) {
        return false;
    }
    // 重复初始化不能清掉已有状态。
    if (s_list.next_id == 0) {
        alarm_list_init(&s_list);
        countdown_list_init(&s_countdown);
    }
    return true;
}

bool alarm_runtime_snapshot(AlarmSnapshot *out)
{
    if (!out) {
        return false;
    }
    *out = {};
    ScopedSemaphoreLock lock(s_runtime_mutex);
    if (!lock) {
        return false;
    }
    *out = build_snapshot_locked();
    return true;
}

bool alarm_runtime_is_enabled()
{
    return s_enabled.load(std::memory_order_acquire);
}

bool alarm_runtime_ring_info(AlarmRingInfo *out)
{
    if (!out) {
        return false;
    }
    *out = {};
    ScopedSemaphoreLock lock(s_runtime_mutex);
    if (!lock) {
        return false;
    }
    *out = s_ring;
    return true;
}

bool alarm_runtime_list_copy(AlarmList *out)
{
    if (!out) {
        return false;
    }
    alarm_list_init(out);
    ScopedSemaphoreLock lock(s_runtime_mutex);
    if (!lock) {
        return false;
    }
    *out = s_list;
    return true;
}

bool alarm_runtime_countdown_copy(CountdownList *out)
{
    if (!out) {
        return false;
    }
    countdown_list_init(out);
    ScopedSemaphoreLock lock(s_runtime_mutex);
    if (!lock) {
        return false;
    }
    *out = s_countdown;
    return true;
}

bool alarm_runtime_list_replace(const AlarmList &list)
{
    ScopedSemaphoreLock lock(s_runtime_mutex);
    if (!lock) {
        return false;
    }
    s_list = list;
    changed_locked();
    return true;
}

bool alarm_runtime_list_add(int hour,
                            int minute,
                            uint8_t weekday_mask,
                            const char *label,
                            int32_t armed_stamp,
                            AlarmAddResult *result)
{
    ScopedSemaphoreLock lock(s_runtime_mutex);
    if (!lock) {
        return false;
    }
    const AlarmAddResult added =
        alarm_list_add(&s_list, hour, minute, weekday_mask, label, armed_stamp);
    if (result) {
        *result = added;
    }
    if (added.status == AlarmAddStatus::kAdded ||
        added.status == AlarmAddStatus::kUpdatedExisting ||
        added.status == AlarmAddStatus::kReplacedStale) {
        changed_locked();
    }
    return true;
}

bool alarm_runtime_list_remove(uint8_t id)
{
    ScopedSemaphoreLock lock(s_runtime_mutex);
    if (!lock) {
        return false;
    }
    if (!alarm_list_remove(&s_list, id)) {
        return false;
    }
    changed_locked();
    return true;
}

bool alarm_runtime_list_set_enabled(uint8_t id, bool enabled, int32_t armed_stamp)
{
    ScopedSemaphoreLock lock(s_runtime_mutex);
    if (!lock) {
        return false;
    }
    if (!alarm_list_set_enabled(&s_list, id, enabled, armed_stamp)) {
        return false;
    }
    changed_locked();
    return true;
}

int alarm_runtime_list_remove_all()
{
    ScopedSemaphoreLock lock(s_runtime_mutex);
    if (!lock) {
        return -1;
    }
    const int removed = s_list.count;
    if (removed > 0) {
        alarm_list_clear(&s_list);
        changed_locked();
    }
    return removed;
}

int alarm_runtime_list_disable_all()
{
    ScopedSemaphoreLock lock(s_runtime_mutex);
    if (!lock) {
        return -1;
    }
    int changed = 0;
    for (int i = 0; i < s_list.count; ++i) {
        if (s_list.entries[i].enabled) {
            s_list.entries[i].enabled = false;
            ++changed;
        }
    }
    if (changed > 0) {
        changed_locked();
    }
    return changed;
}

bool alarm_runtime_list_arm_unarmed(int32_t now_stamp)
{
    ScopedSemaphoreLock lock(s_runtime_mutex);
    if (!lock) {
        return false;
    }
    // 上膛只改运行时字段，对外可见状态没有变化，不递增版本，避免 UI 无谓重绘。
    alarm_list_arm_unarmed(&s_list, now_stamp);
    return true;
}

bool alarm_runtime_countdown_add(int64_t now_us,
                                 uint32_t duration_seconds,
                                 const char *label,
                                 CountdownAddResult *result)
{
    ScopedSemaphoreLock lock(s_runtime_mutex);
    if (!lock) {
        return false;
    }
    const CountdownAddResult added =
        countdown_list_add(&s_countdown, now_us, duration_seconds, label);
    if (result) {
        *result = added;
    }
    if (added.status == CountdownAddStatus::kAdded) {
        changed_locked();
    }
    return true;
}

bool alarm_runtime_countdown_cancel(uint8_t id)
{
    ScopedSemaphoreLock lock(s_runtime_mutex);
    if (!lock) {
        return false;
    }
    if (!countdown_list_cancel(&s_countdown, id)) {
        return false;
    }
    changed_locked();
    return true;
}

int alarm_runtime_countdown_cancel_all()
{
    ScopedSemaphoreLock lock(s_runtime_mutex);
    if (!lock) {
        return -1;
    }
    const int cancelled = s_countdown.count;
    if (cancelled > 0) {
        countdown_list_clear(&s_countdown);
        changed_locked();
    }
    return cancelled;
}

bool alarm_runtime_take_due(const AlarmLocalClock *clock, int64_t now_us, AlarmDueBatch *out)
{
    if (!out) {
        return false;
    }
    *out = AlarmDueBatch{};
    ScopedSemaphoreLock lock(s_runtime_mutex);
    if (!lock) {
        return false;
    }
    bool any_change = false;
    if (clock) {
        uint8_t due[kAlarmMaxCount] = {};
        const int count = alarm_list_collect_due(s_list, *clock, due, sizeof(due));
        if (count > 0) {
            out->alarm_count = count;
            out->ring.hour = s_list.entries[due[0]].hour;
            out->ring.minute = s_list.entries[due[0]].minute;
            for (int i = 0; i < count; ++i) {
                const AlarmEntry &entry = s_list.entries[due[i]];
                append_label(out->ring.label, sizeof(out->ring.label), entry.label);
                if (entry.weekday_mask == kAlarmWeekdayOnce) {
                    out->list_changed = true; // 单次闹钟将被停用
                }
            }
            alarm_list_mark_fired(&s_list, due, count, alarm_clock_stamp(*clock));
            any_change = true;
        }
    }
    CountdownEntry expired[kCountdownMaxCount] = {};
    const int expired_count =
        countdown_list_take_expired(&s_countdown, now_us, expired, kCountdownMaxCount);
    if (expired_count > 0) {
        out->countdown_count = expired_count;
        for (int i = 0; i < expired_count; ++i) {
            append_label(out->ring.label, sizeof(out->ring.label), expired[i].label);
        }
        if (out->alarm_count == 0) {
            out->ring.countdown = true;
            out->ring.countdown_total_seconds = expired[0].total_ms / 1000U;
        }
        any_change = true;
    }
    out->ring.ringing = out->any();
    if (any_change) {
        changed_locked();
    }
    return true;
}

int64_t alarm_runtime_next_wait_ms(const AlarmLocalClock *clock, int64_t now_us)
{
    ScopedSemaphoreLock lock(s_runtime_mutex);
    if (!lock) {
        return -1;
    }
    int64_t best = clock ? alarm_list_next_wait_ms(s_list, *clock) : -1;
    const int64_t countdown_wait = countdown_list_next_wait_ms(s_countdown, now_us);
    if (countdown_wait >= 0 && (best < 0 || countdown_wait < best)) {
        best = countdown_wait;
    }
    return best;
}

bool alarm_runtime_targets_minute_after(const AlarmLocalClock &clock, uint32_t delay_ms)
{
    ScopedSemaphoreLock lock(s_runtime_mutex);
    if (!lock) {
        return false;
    }
    return alarm_list_targets_minute_after(s_list, clock, delay_ms);
}

bool alarm_runtime_ring_begin(const AlarmRingInfo &info)
{
    ScopedSemaphoreLock lock(s_runtime_mutex);
    if (!lock) {
        return false;
    }
    s_ring = info;
    s_ring.ringing = true;
    s_ring.label[sizeof(s_ring.label) - 1] = '\0';
    changed_locked();
    return true;
}

bool alarm_runtime_ring_end()
{
    ScopedSemaphoreLock lock(s_runtime_mutex);
    if (!lock) {
        return false;
    }
    s_ring = {};
    changed_locked();
    return true;
}
