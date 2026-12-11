// 实现多闹钟与倒计时的后台触发、响铃、持久化；设置入口由小智 MCP 与设置菜单提供。
#include "alarm_services.h"

#include "alarm_list_storage.h"
#include "alarm_runtime_state.h"
#include "app_metadata.h"
#include "audio_services.h"
#include "pomodoro_services.h"
#include "reminder_schedule.h"
#include "scoped_heap_buffer.h"
#include "sensor_time.h"
#include "task_notification_target.h"
#include "ui_task_notify.h"
#include "xiaozhi_ai.h"
#include "xiaozhi_mcp.h"

#include <atomic>
#include <ctime>
#include <cstdio>
#include <cstring>

#include <esp_log.h>
#include <esp_timer.h>

namespace {
constexpr int kAlarmSoundIndex = 1; // 设置页“声音选择 2”。
constexpr uint32_t kAlarmMaximumRingMs = 60U * 1000U;
constexpr uint32_t kAlarmRepeatPauseMs = 5U * 1000U;
constexpr uint32_t kAlarmAudioReleaseWaitMs = 3000U;
constexpr uint32_t kAlarmAudioReleasePollMs = 20U;
// 没有更近的目标时最长睡多久；时间被改动时另有任务通知唤醒，这里只是兜底。
constexpr int64_t kAlarmMaxSleepMs = 24LL * 60 * 60 * 1000;
constexpr const char *kAlarmPomodoroConflictResult =
    "alarm rejected: active pomodoro ends in the same minute";
constexpr const char *kAlarmRingingResult = "alarm rejected: an alarm is ringing";
constexpr const char *kAlarmListFullResult =
    "alarm list is full (16); delete an alarm before adding another";
constexpr const char *kAlarmRejectedResult = "alarm rejected";

TaskNotificationTarget s_alarm_task_target;
std::atomic<bool> s_stop_requested{false};
std::atomic<bool> s_save_pending{false};

bool read_local_clock(AlarmLocalClock *out)
{
    const int64_t wall_clock_ms = reminder_wall_clock_ms();
    if (!out || wall_clock_ms < 0) {
        return false;
    }
    const time_t seconds = static_cast<time_t>(wall_clock_ms / 1000);
    struct tm local = {};
    if (!localtime_r(&seconds, &local) || !is_tm_plausible(local)) {
        return false;
    }
    *out = alarm_clock_from_tm(local, static_cast<int>(wall_clock_ms % 1000));
    return true;
}

void wake_alarm_task()
{
    (void)s_alarm_task_target.notify();
}

void publish_change()
{
    wake_alarm_task();
    notify_ui_task();
}

// 列表较大，放堆里而不是任务栈（闹钟任务栈很小）。
bool persist_list_now()
{
    ScopedHeapBuffer<uint8_t> buffer(sizeof(AlarmList),
                                     HeapBufferInit::kZeroed,
                                     HeapBufferStorage::kPsramPreferred);
    if (!buffer) {
        ESP_LOGW(TAG, "alarm persist: no memory");
        return false;
    }
    AlarmList *list = reinterpret_cast<AlarmList *>(buffer.get());
    if (!alarm_runtime_list_copy(list)) {
        return false;
    }
    const alarm_list_storage::WriteResult result = alarm_list_storage::write(*list);
    if (result.status != alarm_list_storage::WriteStatus::kSaved) {
        ESP_LOGW(TAG,
                 "alarm NVS save failed status=%d err=%s",
                 static_cast<int>(result.status),
                 esp_err_to_name(result.error));
        return false;
    }
    return true;
}

// persist_now=false 只标记待保存：小智实时语音期间不应写 Flash。
bool finish_mutation(bool persist_now)
{
    bool saved = true;
    if (persist_now) {
        s_save_pending.store(false);
        if (!persist_list_now()) {
            s_save_pending.store(true); // 稍后由 flush 重试
            saved = false;
        }
    } else {
        s_save_pending.store(true);
    }
    publish_change();
    return saved;
}

bool load_alarms()
{
    ScopedHeapBuffer<uint8_t> buffer(sizeof(AlarmList),
                                     HeapBufferInit::kZeroed,
                                     HeapBufferStorage::kPsramPreferred);
    if (!buffer) {
        return false;
    }
    AlarmList *list = reinterpret_cast<AlarmList *>(buffer.get());
    const alarm_list_storage::ReadResult loaded = alarm_list_storage::read(list);
    switch (loaded.status) {
    case alarm_list_storage::ReadStatus::kLoaded:
    case alarm_list_storage::ReadStatus::kEmpty:
        (void)alarm_runtime_list_replace(*list);
        return true;
    case alarm_list_storage::ReadStatus::kMigrated:
        (void)alarm_runtime_list_replace(*list);
        // 立刻写成新格式，之后不再依赖旧记录。
        ESP_LOGI(TAG, "alarm migrated from single-alarm record");
        s_save_pending.store(true);
        return true;
    case alarm_list_storage::ReadStatus::kCorrupt:
        ESP_LOGW(TAG, "alarm list corrupt, starting empty");
        (void)alarm_runtime_list_replace(*list); // read 已给出空列表
        s_save_pending.store(true);              // 用空列表覆盖损坏数据
        return false;
    case alarm_list_storage::ReadStatus::kOpenFailed:
    default:
        ESP_LOGW(TAG, "alarm NVS load failed: %s", esp_err_to_name(loaded.error));
        (void)alarm_runtime_list_replace(*list);
        return false;
    }
}

bool alarm_stop_callback()
{
    return s_stop_requested.load();
}

void request_alarm_stop()
{
    s_stop_requested.store(true);
    wake_alarm_task();
}

bool wait_interruptible(uint32_t delay_ms)
{
    TickType_t started = xTaskGetTickCount();
    TickType_t duration = pdMS_TO_TICKS(delay_ms);
    while (!s_stop_requested.load()) {
        const TickType_t elapsed = xTaskGetTickCount() - started;
        if (elapsed >= duration) {
            break;
        }
        const TickType_t remaining = duration - elapsed;
        ulTaskNotifyTake(pdTRUE, remaining);
    }
    return !s_stop_requested.load();
}

void wait_for_xiaozhi_audio_release()
{
    xiaozhi_ai_set_alarm_suspended(true);
    (void)wait_for_audio_playback_idle(kAlarmAudioReleaseWaitMs,
                                       kAlarmAudioReleasePollMs,
                                       alarm_stop_callback);
}

bool flush_pending_save_internal()
{
    if (!s_save_pending.exchange(false)) {
        return true;
    }
    if (!persist_list_now()) {
        s_save_pending.store(true);
        return false;
    }
    return true;
}

void run_alarm_ring(const AlarmDueBatch &due)
{
    s_stop_requested.store(false);
    // 先发布响铃状态让界面弹层出现，再释放小智音频、写 NVS；避免实时语音期间 Flash 写入。
    (void)alarm_runtime_ring_begin(due.ring);
    notify_ui_task();
    wait_for_xiaozhi_audio_release();
    if (due.list_changed) {
        s_save_pending.store(true);
        if (!flush_pending_save_internal()) {
            ESP_LOGW(TAG, "alarm auto-disable persistence failed");
        }
    }

    TickType_t started = xTaskGetTickCount();
    TickType_t maximum_duration = pdMS_TO_TICKS(kAlarmMaximumRingMs);
    while (!s_stop_requested.load() && xTaskGetTickCount() - started < maximum_duration) {
        if (play_chime_sound_blocking(kAlarmSoundIndex, alarm_stop_callback)) {
            if (!wait_interruptible(kAlarmRepeatPauseMs)) {
                break;
            }
        } else {
            // 其他短提示音正在占用 Codec 时稍后重试，但总时长仍受 1 分钟限制。
            if (!wait_interruptible(250)) {
                break;
            }
        }
    }
    xiaozhi_ai_set_alarm_suspended(false);
    (void)alarm_runtime_ring_end();
    notify_ui_task();
    if (!flush_pending_save_internal()) {
        ESP_LOGW(TAG, "alarm deferred save failed");
    }
    ESP_LOGI(TAG,
             "alarm finished alarms=%d countdowns=%d stopped=%d",
             due.alarm_count,
             due.countdown_count,
             s_stop_requested.load() ? 1 : 0);
}

// 与运行中的番茄钟是否落在同一分钟（针对一个尚未加入的候选闹钟）。
bool candidate_conflicts_with_pomodoro(int hour,
                                       int minute,
                                       uint8_t weekday_mask,
                                       const AlarmLocalClock &clock)
{
    PomodoroSnapshot pomodoro = {};
    pomodoro_get_snapshot(&pomodoro);
    if (pomodoro.state != kPomodoroRunning || pomodoro.remaining_ms == 0) {
        return false;
    }
    AlarmList candidate;
    alarm_list_init(&candidate);
    if (alarm_list_add(&candidate, hour, minute, weekday_mask, "", kAlarmStampNever).status !=
        AlarmAddStatus::kAdded) {
        return false;
    }
    return alarm_list_targets_minute_after(candidate, clock, pomodoro.remaining_ms);
}

void copy_result(char *result, size_t result_len, const char *text)
{
    if (result && result_len > 0) {
        strlcpy(result, text, result_len);
    }
}

bool mcp_set_alarm(const XiaozhiMcpAlarmRequest &request, char *result, size_t result_len)
{
    const AlarmAddReport report = alarm_add(request.hour,
                                            request.minute,
                                            request.repeat_mask,
                                            request.label,
                                            /*persist_now=*/false);
    switch (report.outcome) {
    case AlarmAddOutcome::kAdded:
    case AlarmAddOutcome::kUpdatedExisting:
    case AlarmAddOutcome::kReplacedStale: {
        char repeat[32] = {};
        alarm_repeat_text(request.repeat_mask, repeat, sizeof(repeat));
        if (result && result_len > 0) {
            snprintf(result,
                     result_len,
                     "{\"id\":%u,\"enabled\":true,\"hour\":%d,\"minute\":%d,\"repeat\":\"%s\"}",
                     static_cast<unsigned>(report.id),
                     request.hour,
                     request.minute,
                     repeat);
        }
        return true;
    }
    case AlarmAddOutcome::kListFull:
        copy_result(result, result_len, kAlarmListFullResult);
        return false;
    case AlarmAddOutcome::kRinging:
        copy_result(result, result_len, kAlarmRingingResult);
        return false;
    case AlarmAddOutcome::kPomodoroConflict:
        ESP_LOGW(TAG, "alarm rejected by active pomodoro minute conflict");
        copy_result(result, result_len, kAlarmPomodoroConflictResult);
        return false;
    case AlarmAddOutcome::kInvalid:
    case AlarmAddOutcome::kSaveFailed:
    default:
        copy_result(result, result_len, kAlarmRejectedResult);
        return false;
    }
}

bool mcp_disable_alarm(char *result, size_t result_len)
{
    const int changed = alarm_disable_all(/*persist_now=*/false);
    if (result && result_len > 0) {
        snprintf(result, result_len, "{\"enabled\":false,\"disabled_count\":%d}",
                 changed < 0 ? 0 : changed);
    }
    return changed >= 0;
}

// 追加一整行；放不下就整行丢弃，保证文本不会在汉字中间被截断。
bool append_line(char *out, size_t out_len, size_t *used, const char *line)
{
    const size_t line_len = strlen(line);
    if (*used + line_len + 1 > out_len) {
        return false;
    }
    memcpy(out + *used, line, line_len + 1);
    *used += line_len;
    return true;
}

bool mcp_list_alarms(char *result, size_t result_len)
{
    ScopedHeapBuffer<uint8_t> buffer(sizeof(AlarmList) + sizeof(CountdownList),
                                     HeapBufferInit::kZeroed,
                                     HeapBufferStorage::kPsramPreferred);
    if (!buffer || !result || result_len == 0) {
        return false;
    }
    AlarmList *alarms = reinterpret_cast<AlarmList *>(buffer.get());
    CountdownList *countdowns =
        reinterpret_cast<CountdownList *>(buffer.get() + sizeof(AlarmList));
    int64_t now_us = 0;
    if (!alarm_list_snapshot(alarms) || !countdown_list_snapshot(countdowns, &now_us)) {
        return false;
    }
    result[0] = '\0';
    size_t used = 0;
    char line[192];
    if (alarms->count == 0 && countdowns->count == 0) {
        copy_result(result, result_len, "no alarms or countdowns");
        return true;
    }
    for (int i = 0; i < alarms->count; ++i) {
        const AlarmEntry &entry = alarms->entries[i];
        char repeat[32] = {};
        alarm_repeat_text(entry.weekday_mask, repeat, sizeof(repeat));
        snprintf(line,
                 sizeof(line),
                 "alarm id=%u %02d:%02d %s %s%s%s\n",
                 static_cast<unsigned>(entry.id),
                 entry.hour,
                 entry.minute,
                 repeat,
                 entry.enabled ? "on" : "off",
                 entry.label[0] ? " label=" : "",
                 entry.label);
        if (!append_line(result, result_len, &used, line)) {
            break;
        }
    }
    for (int i = 0; i < countdowns->count; ++i) {
        const CountdownEntry &entry = countdowns->entries[i];
        const uint32_t remaining_s = (countdown_remaining_ms(entry, now_us) + 999U) / 1000U;
        snprintf(line,
                 sizeof(line),
                 "countdown id=%u remaining=%lus%s%s\n",
                 static_cast<unsigned>(entry.id),
                 static_cast<unsigned long>(remaining_s),
                 entry.label[0] ? " label=" : "",
                 entry.label);
        if (!append_line(result, result_len, &used, line)) {
            break;
        }
    }
    return true;
}

bool mcp_delete_alarm(const XiaozhiMcpTargetRequest &request, char *result, size_t result_len)
{
    if (request.all) {
        const int removed = alarm_remove_all(/*persist_now=*/false);
        if (result && result_len > 0) {
            snprintf(result, result_len, "{\"deleted_count\":%d}", removed);
        }
        return true;
    }
    if (!alarm_remove(request.id, /*persist_now=*/false)) {
        copy_result(result, result_len, "no alarm with that id; call self.alarm.list");
        return false;
    }
    if (result && result_len > 0) {
        snprintf(result, result_len, "{\"deleted_id\":%u}", static_cast<unsigned>(request.id));
    }
    return true;
}

bool mcp_set_countdown(const XiaozhiMcpCountdownRequest &request, char *result, size_t result_len)
{
    const CountdownAddReport report = countdown_add(request.duration_seconds, request.label);
    switch (report.outcome) {
    case CountdownAddOutcome::kAdded:
        if (result && result_len > 0) {
            snprintf(result,
                     result_len,
                     "{\"id\":%u,\"duration_seconds\":%lu}",
                     static_cast<unsigned>(report.id),
                     static_cast<unsigned long>(request.duration_seconds));
        }
        return true;
    case CountdownAddOutcome::kListFull:
        copy_result(result, result_len,
                    "countdown list is full (4); cancel one before adding another");
        return false;
    case CountdownAddOutcome::kInvalid:
    default:
        copy_result(result, result_len, "countdown rejected");
        return false;
    }
}

bool mcp_cancel_countdown(const XiaozhiMcpTargetRequest &request, char *result, size_t result_len)
{
    if (request.all) {
        const int cancelled = countdown_cancel_all();
        if (result && result_len > 0) {
            snprintf(result, result_len, "{\"cancelled_count\":%d}", cancelled);
        }
        return true;
    }
    if (!countdown_cancel(request.id)) {
        copy_result(result, result_len, "no countdown with that id; call self.alarm.list");
        return false;
    }
    if (result && result_len > 0) {
        snprintf(result, result_len, "{\"cancelled_id\":%u}", static_cast<unsigned>(request.id));
    }
    return true;
}
} // namespace

bool alarm_services_init()
{
    if (!alarm_runtime_state_init()) {
        return false;
    }
    (void)load_alarms();
    // 迁移或修复得到的列表在启动阶段就落盘：此时没有实时语音，不存在避让 Flash 写入的顾虑。
    (void)flush_pending_save_internal();
    xiaozhi_mcp_register_alarm_handler(mcp_set_alarm);
    xiaozhi_mcp_register_alarm_disable_handler(mcp_disable_alarm);
    xiaozhi_mcp_register_alarm_list_handler(mcp_list_alarms);
    xiaozhi_mcp_register_alarm_delete_handler(mcp_delete_alarm);
    xiaozhi_mcp_register_countdown_handler(mcp_set_countdown);
    xiaozhi_mcp_register_countdown_cancel_handler(mcp_cancel_countdown);
    return true;
}

void alarm_task(void *)
{
    s_alarm_task_target.publish(xTaskGetCurrentTaskHandle());
    for (;;) {
        AlarmLocalClock clock = {};
        const bool time_valid = read_local_clock(&clock);
        const int64_t now_us = esp_timer_get_time();
        if (time_valid) {
            // 时间刚变得可信时，给尚未上膛的闹钟打上当前分钟，只对未来的计划生效。
            (void)alarm_runtime_list_arm_unarmed(alarm_clock_stamp(clock));
        }
        AlarmDueBatch due;
        if (alarm_runtime_take_due(time_valid ? &clock : nullptr, now_us, &due) && due.any()) {
            run_alarm_ring(due);
            continue; // 响铃期间时间已推进，重新评估（可能还有刚到点的）
        }
        const int64_t wait_ms = alarm_runtime_next_wait_ms(time_valid ? &clock : nullptr, now_us);
        TickType_t wait_ticks = portMAX_DELAY;
        if (wait_ms >= 0) {
            const int64_t bounded = wait_ms > kAlarmMaxSleepMs ? kAlarmMaxSleepMs : wait_ms;
            wait_ticks = pdMS_TO_TICKS(static_cast<uint32_t>(bounded));
            if (wait_ticks == 0) {
                wait_ticks = 1;
            }
        }
        ulTaskNotifyTake(pdTRUE, wait_ticks);
    }
}

void alarm_get_snapshot(AlarmSnapshot *out)
{
    if (!out) {
        return;
    }
    if (!alarm_runtime_snapshot(out)) {
        *out = {};
    }
}

bool alarm_is_enabled()
{
    return alarm_runtime_is_enabled();
}

bool alarm_get_ring_info(AlarmRingInfo *out)
{
    return alarm_runtime_ring_info(out);
}

bool alarm_list_snapshot(AlarmList *out)
{
    return alarm_runtime_list_copy(out);
}

bool countdown_list_snapshot(CountdownList *out, int64_t *now_us)
{
    if (now_us) {
        *now_us = esp_timer_get_time();
    }
    return alarm_runtime_countdown_copy(out);
}

AlarmAddReport alarm_add(int hour,
                         int minute,
                         uint8_t weekday_mask,
                         const char *label,
                         bool persist_now)
{
    AlarmAddReport report;
    if (!alarm_time_fields_valid(hour, minute) || !alarm_weekday_mask_valid(weekday_mask)) {
        return report;
    }
    AlarmSnapshot snapshot = {};
    alarm_get_snapshot(&snapshot);
    if (snapshot.ringing) {
        report.outcome = AlarmAddOutcome::kRinging;
        return report;
    }
    AlarmLocalClock clock = {};
    const bool time_valid = read_local_clock(&clock);
    if (time_valid && candidate_conflicts_with_pomodoro(hour, minute, weekday_mask, clock)) {
        report.outcome = AlarmAddOutcome::kPomodoroConflict;
        return report;
    }
    const int32_t armed = time_valid ? alarm_clock_stamp(clock) : kAlarmStampNever;
    AlarmAddResult added;
    if (!alarm_runtime_list_add(hour, minute, weekday_mask, label, armed, &added)) {
        return report;
    }
    switch (added.status) {
    case AlarmAddStatus::kAdded:
        report.outcome = AlarmAddOutcome::kAdded;
        break;
    case AlarmAddStatus::kUpdatedExisting:
        report.outcome = AlarmAddOutcome::kUpdatedExisting;
        break;
    case AlarmAddStatus::kReplacedStale:
        report.outcome = AlarmAddOutcome::kReplacedStale;
        break;
    case AlarmAddStatus::kListFull:
        report.outcome = AlarmAddOutcome::kListFull;
        return report;
    case AlarmAddStatus::kInvalid:
    default:
        return report;
    }
    report.id = added.id;
    if (!finish_mutation(persist_now)) {
        report.outcome = AlarmAddOutcome::kSaveFailed;
    }
    ESP_LOGI(TAG, "alarm add id=%u %02d:%02d mask=0x%02x", static_cast<unsigned>(added.id),
             hour, minute, static_cast<unsigned>(weekday_mask));
    return report;
}

bool alarm_remove(uint8_t id, bool persist_now)
{
    if (!alarm_runtime_list_remove(id)) {
        return false;
    }
    return finish_mutation(persist_now);
}

bool alarm_set_entry_enabled(uint8_t id, bool enabled, bool persist_now)
{
    AlarmLocalClock clock = {};
    const int32_t armed = read_local_clock(&clock) ? alarm_clock_stamp(clock) : kAlarmStampNever;
    if (!alarm_runtime_list_set_enabled(id, enabled, armed)) {
        return false;
    }
    return finish_mutation(persist_now);
}

int alarm_remove_all(bool persist_now)
{
    const int removed = alarm_runtime_list_remove_all();
    if (removed > 0) {
        (void)finish_mutation(persist_now);
    }
    return removed;
}

int alarm_disable_all(bool persist_now)
{
    const int changed = alarm_runtime_list_disable_all();
    if (changed > 0) {
        (void)finish_mutation(persist_now);
    }
    return changed;
}

bool alarm_disable()
{
    const int changed = alarm_runtime_list_disable_all();
    if (changed < 0) {
        return false;
    }
    return changed == 0 ? true : finish_mutation(/*persist_now=*/true);
}

CountdownAddReport countdown_add(uint32_t duration_seconds, const char *label)
{
    CountdownAddReport report;
    CountdownAddResult added;
    if (!alarm_runtime_countdown_add(esp_timer_get_time(), duration_seconds, label, &added)) {
        return report;
    }
    switch (added.status) {
    case CountdownAddStatus::kAdded:
        report.outcome = CountdownAddOutcome::kAdded;
        report.id = added.id;
        publish_change();
        break;
    case CountdownAddStatus::kListFull:
        report.outcome = CountdownAddOutcome::kListFull;
        break;
    case CountdownAddStatus::kInvalid:
    default:
        break;
    }
    return report;
}

bool countdown_cancel(uint8_t id)
{
    if (!alarm_runtime_countdown_cancel(id)) {
        return false;
    }
    publish_change();
    return true;
}

int countdown_cancel_all()
{
    const int cancelled = alarm_runtime_countdown_cancel_all();
    if (cancelled > 0) {
        publish_change();
    }
    return cancelled;
}

bool alarm_targets_minute_after(uint32_t delay_ms)
{
    AlarmLocalClock clock = {};
    if (!read_local_clock(&clock)) {
        return false;
    }
    return alarm_runtime_targets_minute_after(clock, delay_ms);
}

bool alarm_stop_ringing_from_button()
{
    AlarmSnapshot snapshot = {};
    alarm_get_snapshot(&snapshot);
    if (!snapshot.ringing) {
        return false;
    }
    request_alarm_stop();
    return true;
}

void alarm_notify_time_changed()
{
    (void)s_alarm_task_target.notify();
}

bool alarm_clear_saved_state()
{
    s_stop_requested.store(true);
    s_save_pending.store(false);
    (void)alarm_runtime_list_remove_all();
    (void)alarm_runtime_countdown_cancel_all();
    const alarm_list_storage::ClearResult result = alarm_list_storage::clear();
    wake_alarm_task();
    notify_ui_task();
    if (result.status == alarm_list_storage::ClearStatus::kOpenFailed ||
        result.status == alarm_list_storage::ClearStatus::kEraseFailed) {
        ESP_LOGW(TAG, "alarm NVS clear failed: %s", esp_err_to_name(result.error));
        return false;
    }
    return true;
}

bool alarm_save_pending()
{
    return s_save_pending.load();
}

bool alarm_flush_pending_save()
{
    return flush_pending_save_internal();
}
