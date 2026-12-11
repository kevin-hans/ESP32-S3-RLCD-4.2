// 验证闹钟/倒计时/响铃信息的一致快照、批量到点处理、label 汇总和多线程下的状态不变量。
#include "alarm_runtime_state.h"

#include <assert.h>
#include <atomic>
#include <stdio.h>
#include <string.h>
#include <string>
#include <thread>

namespace {

constexpr int32_t kFriday = 20798; // 2026-12-11
constexpr int64_t kSecond = 1000000;

AlarmLocalClock clk(int32_t day, int weekday, int hour, int minute, int second = 0)
{
    AlarmLocalClock clock = {};
    clock.day_number = day;
    clock.weekday = static_cast<uint8_t>(weekday);
    clock.minute_of_day = static_cast<uint16_t>(hour * 60 + minute);
    clock.second = static_cast<uint8_t>(second);
    return clock;
}

void test_uninitialised_is_safe()
{
    AlarmSnapshot snapshot = {};
    assert(!alarm_runtime_snapshot(&snapshot));
    AlarmList list;
    assert(!alarm_runtime_list_copy(&list));
    assert(list.count == 0); // 失败时也得到合法的空列表
    assert(!alarm_runtime_list_replace(list));
    AlarmDueBatch batch;
    assert(!alarm_runtime_take_due(nullptr, 0, &batch));
    assert(!batch.any());
    assert(alarm_runtime_next_wait_ms(nullptr, 0) == -1);
    assert(!alarm_runtime_is_enabled());
    assert(!alarm_runtime_ring_begin(AlarmRingInfo{}));
}

void test_basic_state_and_version()
{
    assert(alarm_runtime_state_init());
    assert(alarm_runtime_state_init()); // 重复初始化无害
    AlarmSnapshot s = {};
    assert(alarm_runtime_snapshot(&s));
    assert(!s.enabled && !s.ringing && s.alarm_count == 0 && s.countdown_count == 0);
    const uint32_t v0 = s.version;

    AlarmAddResult added;
    assert(alarm_runtime_list_add(7, 0, kAlarmWeekdayWorkdays, "上班", 0, &added));
    assert(added.status == AlarmAddStatus::kAdded);
    const uint8_t first_id = added.id;
    assert(alarm_runtime_snapshot(&s));
    assert(s.enabled && s.alarm_count == 1 && s.enabled_count == 1 && s.version > v0);
    assert(alarm_runtime_is_enabled());

    // 重复添加相同闹钟仍是一次成功变更（更新），版本递增；非法输入不改变版本。
    const uint32_t v1 = s.version;
    assert(alarm_runtime_list_add(99, 0, 0, "", 0, &added));
    assert(added.status == AlarmAddStatus::kInvalid);
    assert(alarm_runtime_snapshot(&s) && s.version == v1);

    assert(alarm_runtime_list_set_enabled(first_id, false, 0));
    assert(alarm_runtime_snapshot(&s));
    assert(!s.enabled && s.alarm_count == 1 && s.enabled_count == 0);
    assert(!alarm_runtime_is_enabled());
    assert(!alarm_runtime_list_set_enabled(200, true, 0));
    assert(!alarm_runtime_list_remove(200));

    // 倒计时存在时，状态栏也算“有提醒在等待”。
    CountdownAddResult cd;
    assert(alarm_runtime_countdown_add(0, 60, "泡茶", &cd));
    assert(cd.status == CountdownAddStatus::kAdded);
    assert(alarm_runtime_snapshot(&s));
    assert(s.enabled && s.countdown_count == 1);
    assert(alarm_runtime_countdown_cancel(cd.id));
    assert(!alarm_runtime_countdown_cancel(cd.id));
    assert(alarm_runtime_snapshot(&s) && !s.enabled);

    assert(alarm_runtime_list_remove_all() == 1);
    assert(alarm_runtime_list_remove_all() == 0);
    assert(alarm_runtime_countdown_cancel_all() == 0);
}

void test_disable_all_and_remove_all()
{
    alarm_runtime_list_remove_all();
    AlarmAddResult r;
    alarm_runtime_list_add(6, 0, kAlarmWeekdayAll, "", 0, &r);
    alarm_runtime_list_add(7, 0, kAlarmWeekdayOnce, "", 0, &r);
    alarm_runtime_list_add(8, 0, kAlarmWeekdayWeekend, "", 0, &r);
    AlarmSnapshot s = {};
    alarm_runtime_snapshot(&s);
    assert(s.alarm_count == 3 && s.enabled_count == 3);
    const uint32_t before = s.version;
    // 停用全部：条目保留，只是不再启用。
    assert(alarm_runtime_list_disable_all() == 3);
    alarm_runtime_snapshot(&s);
    assert(s.alarm_count == 3 && s.enabled_count == 0 && s.version > before);
    // 再次停用没有变化，不应让 UI 白白重绘。
    const uint32_t stable = s.version;
    assert(alarm_runtime_list_disable_all() == 0);
    alarm_runtime_snapshot(&s);
    assert(s.version == stable);
    assert(alarm_runtime_list_remove_all() == 3);
}

void test_take_due_batches_alarms_and_countdowns()
{
    alarm_runtime_list_remove_all();
    alarm_runtime_countdown_cancel_all();
    const int32_t armed = alarm_clock_stamp(clk(kFriday, 5, 6, 0));
    AlarmAddResult r;
    alarm_runtime_list_add(7, 0, kAlarmWeekdayOnce, "吃药", armed, &r);
    alarm_runtime_list_add(7, 0, kAlarmWeekdayAll, "晨跑", armed, &r);
    alarm_runtime_list_add(9, 0, kAlarmWeekdayAll, "晚些", armed, &r);
    CountdownAddResult cd;
    alarm_runtime_countdown_add(0, 5, "煮蛋", &cd);

    AlarmDueBatch batch;
    // 6:30、倒计时未到：什么都不响。
    assert(alarm_runtime_take_due(nullptr, 1 * kSecond, &batch));
    assert(!batch.any() && !batch.ring.ringing);
    const AlarmLocalClock early = clk(kFriday, 5, 6, 30);
    assert(alarm_runtime_take_due(&early, 1 * kSecond, &batch) && !batch.any());

    // 7:00：两个闹钟同一分钟到点 + 倒计时也到期，合并成一次响铃。
    const AlarmLocalClock now = clk(kFriday, 5, 7, 0, 3);
    assert(alarm_runtime_take_due(&now, 6 * kSecond, &batch));
    assert(batch.alarm_count == 2 && batch.countdown_count == 1);
    assert(batch.ring.ringing && !batch.ring.countdown);
    assert(batch.ring.hour == 7 && batch.ring.minute == 0);
    assert(batch.list_changed); // 单次闹钟被停用，需要持久化
    // label 按列表顺序（同时间按 id）用“、”连接，倒计时的 label 在最后。
    assert(strcmp(batch.ring.label, "吃药、晨跑、煮蛋") == 0);

    // 已处理：不会重复到点；单次停用、周期保持启用；倒计时已移除。
    assert(alarm_runtime_take_due(&now, 7 * kSecond, &batch) && !batch.any());
    AlarmList list;
    alarm_runtime_list_copy(&list);
    int enabled = 0;
    for (int i = 0; i < list.count; ++i) {
        enabled += list.entries[i].enabled;
    }
    assert(list.count == 3 && enabled == 2);
    CountdownList countdowns;
    alarm_runtime_countdown_copy(&countdowns);
    assert(countdowns.count == 0);

    // 只有倒计时到期时标记为倒计时，并带上总时长。
    alarm_runtime_countdown_add(100 * kSecond, 90, "", &cd);
    assert(alarm_runtime_take_due(&early, 190 * kSecond, &batch));
    assert(batch.countdown_count == 1 && batch.alarm_count == 0);
    assert(batch.ring.countdown && batch.ring.countdown_total_seconds == 90);
    assert(!batch.list_changed && batch.ring.label[0] == '\0');

    // 墙上时间不可信（clock 为空）时，倒计时照常工作，闹钟不触发。
    alarm_runtime_countdown_add(200 * kSecond, 3, "", &cd);
    assert(alarm_runtime_take_due(nullptr, 204 * kSecond, &batch));
    assert(batch.countdown_count == 1 && batch.alarm_count == 0);
}

void test_label_join_drops_whole_labels_only()
{
    alarm_runtime_list_remove_all();
    alarm_runtime_countdown_cancel_all();
    const int32_t armed = alarm_clock_stamp(clk(kFriday, 5, 6, 0));
    // 4 个 7:00 的闹钟：规则各不相同（否则会被去重成一条），但都包含周五（bit5）；
    // 时间相同所以按 id 排序。
    // 每个 label 45 字节（15 个汉字）：两个加分隔符共 93 字节，第三个放不下，
    // 必须整条丢弃，而不是把汉字截成半个。
    const char *labels[4] = {
        "一一一一一一一一一一一一一一一",
        "二二二二二二二二二二二二二二二",
        "三三三三三三三三三三三三三三三",
        "四四四四四四四四四四四四四四四",
    };
    for (int i = 0; i < 4; ++i) {
        AlarmAddResult r;
        const uint8_t mask = static_cast<uint8_t>((1U << 5) | (i == 0 ? 0 : 1U << (i - 1)));
        alarm_runtime_list_add(7, 0, mask, labels[i], armed, &r);
        assert(r.status == AlarmAddStatus::kAdded);
    }
    AlarmDueBatch batch;
    const AlarmLocalClock now = clk(kFriday, 5, 7, 0);
    assert(alarm_runtime_take_due(&now, 0, &batch));
    assert(batch.alarm_count == 4);
    const std::string expected = std::string(labels[0]) + "、" + labels[1];
    assert(expected.size() == 93 && expected.size() < kAlarmRingLabelLen);
    assert(expected == batch.ring.label);
    alarm_runtime_list_remove_all();
}

void test_next_wait_combines_sources()
{
    alarm_runtime_list_remove_all();
    alarm_runtime_countdown_cancel_all();
    assert(alarm_runtime_next_wait_ms(nullptr, 0) == -1);
    const AlarmLocalClock now = clk(kFriday, 5, 6, 59, 30);
    const int32_t armed = alarm_clock_stamp(now);
    AlarmAddResult r;
    alarm_runtime_list_add(7, 0, kAlarmWeekdayAll, "", armed, &r);
    assert(alarm_runtime_next_wait_ms(&now, 0) == 30000);
    // 时间不可信：忽略闹钟。
    assert(alarm_runtime_next_wait_ms(nullptr, 0) == -1);
    // 倒计时更近则取倒计时；更远则取闹钟。
    CountdownAddResult cd;
    alarm_runtime_countdown_add(0, 10, "", &cd);
    assert(alarm_runtime_next_wait_ms(&now, 0) == 10000);
    assert(alarm_runtime_next_wait_ms(nullptr, 0) == 10000);
    alarm_runtime_countdown_cancel_all();
    alarm_runtime_countdown_add(0, 600, "", &cd);
    assert(alarm_runtime_next_wait_ms(&now, 0) == 30000);
    alarm_runtime_countdown_cancel_all();
    alarm_runtime_list_remove_all();
}

void test_arm_and_conflict_queries()
{
    alarm_runtime_list_remove_all();
    AlarmAddResult r;
    alarm_runtime_list_add(7, 0, kAlarmWeekdayAll, "", kAlarmStampNever, &r);
    AlarmDueBatch batch;
    const AlarmLocalClock seven = clk(kFriday, 5, 7, 0);
    assert(alarm_runtime_take_due(&seven, 0, &batch) && !batch.any()); // 未上膛不触发
    AlarmSnapshot before = {};
    alarm_runtime_snapshot(&before);
    assert(alarm_runtime_list_arm_unarmed(alarm_clock_stamp(seven)));
    AlarmSnapshot after = {};
    alarm_runtime_snapshot(&after);
    assert(after.version == before.version); // 上膛不改变对外状态
    assert(alarm_runtime_take_due(&seven, 0, &batch) && !batch.any());

    assert(alarm_runtime_targets_minute_after(clk(kFriday, 5, 6, 50), 10 * 60 * 1000));
    assert(!alarm_runtime_targets_minute_after(clk(kFriday, 5, 6, 50), 5 * 60 * 1000));
    alarm_runtime_list_remove_all();
}

void test_ring_info()
{
    AlarmRingInfo info = {};
    alarm_runtime_ring_info(&info);
    assert(!info.ringing);
    AlarmRingInfo ring = {};
    ring.hour = 7;
    ring.minute = 30;
    strcpy(ring.label, "开会");
    assert(alarm_runtime_ring_begin(ring));
    alarm_runtime_ring_info(&info);
    assert(info.ringing && info.hour == 7 && strcmp(info.label, "开会") == 0);
    AlarmSnapshot s = {};
    alarm_runtime_snapshot(&s);
    assert(s.ringing);
    assert(alarm_runtime_ring_end());
    alarm_runtime_ring_info(&info);
    assert(!info.ringing && info.label[0] == '\0');
    alarm_runtime_snapshot(&s);
    assert(!s.ringing);
    // label 缓冲被填满、没有结尾 NUL 时，begin 会补上，读取方不会越界。
    memset(ring.label, 'x', sizeof(ring.label));
    assert(alarm_runtime_ring_begin(ring));
    alarm_runtime_ring_info(&info);
    assert(strlen(info.label) == sizeof(info.label) - 1);
    alarm_runtime_ring_end();
}

// 一个线程不断增删闹钟和倒计时并“到点处理”，另一个线程不断取快照并检查不变量。
void test_concurrent_consistency()
{
    alarm_runtime_list_remove_all();
    alarm_runtime_countdown_cancel_all();
    std::atomic<bool> done{false};
    std::atomic<int> violations{0};

    std::thread writer([&]() {
        for (int i = 0; i < 20000; ++i) {
            AlarmAddResult r;
            alarm_runtime_list_add(i % 24, i % 60, i % 2 ? kAlarmWeekdayAll : kAlarmWeekdayOnce,
                                   "压力", kAlarmStampNever, &r);
            if (i % 3 == 0) {
                alarm_runtime_list_disable_all();
            }
            if (i % 5 == 0) {
                alarm_runtime_list_remove_all();
            }
            CountdownAddResult cd;
            alarm_runtime_countdown_add(0, 1 + i % 30, "", &cd);
            AlarmDueBatch batch;
            alarm_runtime_take_due(nullptr, 100 * kSecond, &batch);
            if (i % 7 == 0) {
                alarm_runtime_countdown_cancel_all();
            }
        }
        done = true;
    });
    std::thread reader([&]() {
        uint32_t last_version = 0;
        while (!done) {
            AlarmSnapshot s = {};
            AlarmList list;
            if (!alarm_runtime_snapshot(&s) || !alarm_runtime_list_copy(&list)) {
                ++violations;
                continue;
            }
            if (s.enabled_count > s.alarm_count || s.alarm_count > kAlarmMaxCount ||
                s.countdown_count > kCountdownMaxCount || s.version < last_version) {
                ++violations;
            }
            last_version = s.version;
            // 拷贝出的列表自身必须一致：id 唯一，计数没有越界。
            if (list.count > kAlarmMaxCount) {
                ++violations;
            }
            for (int i = 0; i < list.count; ++i) {
                for (int j = i + 1; j < list.count; ++j) {
                    if (list.entries[i].id == list.entries[j].id) {
                        ++violations;
                    }
                }
            }
        }
    });
    writer.join();
    reader.join();
    assert(violations == 0);
    alarm_runtime_list_remove_all();
    alarm_runtime_countdown_cancel_all();
}

} // namespace

int main()
{
    test_uninitialised_is_safe();
    test_basic_state_and_version();
    test_disable_all_and_remove_all();
    test_take_due_batches_alarms_and_countdowns();
    test_label_join_drops_whole_labels_only();
    test_next_wait_combines_sources();
    test_arm_and_conflict_queries();
    test_ring_info();
    test_concurrent_consistency();
    puts("alarm_runtime_state_host_test: ok");
    return 0;
}
