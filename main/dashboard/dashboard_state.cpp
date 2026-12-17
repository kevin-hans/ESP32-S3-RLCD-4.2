// 实现看板数据仓库：互斥保护、变更即持久化、跨天维护。
#include "dashboard_state.h"

#include <new>

#include "dashboard_storage.h"
#include "dashboard_text.h"
#include "dashboard_date.h"
#include "scoped_semaphore_lock.h"

#include <esp_attr.h>

#include <atomic>
#include <string.h>
#include <time.h>

namespace {
StaticTaskMutex s_mutex;
EXT_RAM_BSS_ATTR DashboardData s_data;
std::atomic<uint32_t> s_version{1};
bool s_ready = false;

void bump()
{
    s_version.fetch_add(1, std::memory_order_relaxed);
}

void persist_todo()
{
    uint8_t buf[kTodoCodecMaxBytes];
    const size_t n = todo_encode(s_data.todo, buf, sizeof(buf));
    if (n > 0) {
        dashboard_storage::save_blob(dashboard_storage::kKeyTodo, buf, n);
    }
}

void persist_days()
{
    uint8_t buf[kDaysCodecMaxBytes];
    const size_t n = days_encode(s_data.days, buf, sizeof(buf));
    if (n > 0) {
        dashboard_storage::save_blob(dashboard_storage::kKeyDays, buf, n);
    }
}

void persist_note()
{
    // 槽 0 沿用旧键 "note"（兼容旧版单条留言），其余槽用 note1..note3。
    for (int i = 0; i < kNoteMaxCount; ++i) {
        uint8_t buf[kNoteCodecMaxBytes];
        const size_t n = note_encode(s_data.notes[i], buf, sizeof(buf));
        if (n > 0) {
            dashboard_storage::save_blob(dashboard_storage::note_key(i), buf, n);
        }
    }
}

void persist_water()
{
    dashboard_storage::save_u32(dashboard_storage::kKeyWater, water_pack(s_data.water));
}

void persist_config()
{
    uint8_t buf[kDashConfigMaxBytes];
    const size_t n = dashboard_config_encode(s_data.config, buf, sizeof(buf));
    if (n > 0) {
        dashboard_storage::save_blob(dashboard_storage::kKeyConfig, buf, n);
    }
}

void load_all()
{
    // 只在 app_main（主任务栈只有 3.5 KB）里调用一次：大缓冲放静态区，不占栈。
    static uint8_t buf[kTodoCodecMaxBytes];
    static TodoList todo_list;
    static DaysList days_list;
    size_t len = 0;
    if (dashboard_storage::load_blob(dashboard_storage::kKeyTodo, buf, sizeof(buf), &len)) {
        TodoList &list = todo_list;
        list = TodoList{};
        if (todo_decode(buf, len, &list)) {
            s_data.todo = list;
        }
    }
    if (dashboard_storage::load_blob(dashboard_storage::kKeyDays, buf, sizeof(buf), &len)) {
        DaysList &list = days_list;
        list = DaysList{};
        if (days_decode(buf, len, &list)) {
            s_data.days = list;
        }
    }
    for (int i = 0; i < kNoteMaxCount; ++i) {
        NoteState note;
        if (dashboard_storage::load_blob(dashboard_storage::note_key(i), buf, sizeof(buf), &len) &&
            note_decode(buf, len, &note)) {
            s_data.notes[i] = note;
        }
    }
    uint32_t packed = 0;
    if (dashboard_storage::load_u32(dashboard_storage::kKeyWater, &packed)) {
        WaterState water;
        if (water_unpack(packed, &water)) {
            s_data.water = water;
        }
    }
    if (dashboard_storage::load_blob(dashboard_storage::kKeyConfig, buf, sizeof(buf), &len)) {
        DashboardConfig config;
        if (dashboard_config_decode(buf, len, &config)) {
            s_data.config = config;
        }
    }
}
} // namespace

DashboardClock dashboard_clock_now()
{
    DashboardClock clock;
    time_t now = time(nullptr);
    struct tm local = {};
    localtime_r(&now, &local);
    // 年份早于 2025 说明时间还没校准。
    if (local.tm_year + 1900 < 2025) {
        return clock;
    }
    clock.valid = true;
    clock.now = now;
    clock.today = civil_date_pack(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
    clock.hour = local.tm_hour;
    clock.minute = local.tm_min;
    clock.weekday = local.tm_wday;
    return clock;
}

bool dashboard_state_init()
{
    if (!s_mutex.init()) {
        return false;
    }
    ScopedSemaphoreLock lock(s_mutex);
    new (&s_data) DashboardData(); // 原地重置：避免在主任务栈上构造 2 KB 以上的临时对象
    s_data.config = dashboard_config_default();
    load_all();
    s_ready = true;
    bump();
    return true;
}

void dashboard_state_get(DashboardData *out)
{
    if (!out) {
        return;
    }
    ScopedSemaphoreLock lock(s_mutex);
    *out = s_ready ? s_data : DashboardData{};
}

bool dashboard_news_enabled()
{
    ScopedSemaphoreLock lock(s_mutex);
    return s_ready && s_data.config.news_enabled;
}

uint32_t dashboard_state_version()
{
    return s_version.load(std::memory_order_relaxed);
}

void dashboard_state_maintain(const DashboardClock &clock)
{
    if (!clock.valid) {
        return;
    }
    ScopedSemaphoreLock lock(s_mutex);
    bool changed = false;
    if (water_roll_day(&s_data.water, clock.today)) {
        persist_water();
        changed = true;
    }
    if (todo_clear_done_before(&s_data.todo, clock.today) > 0) {
        persist_todo();
        changed = true;
    }
    if (days_purge_past(&s_data.days, clock.today) > 0) {
        persist_days();
        changed = true;
    }
    if (note_list_purge(s_data.notes, kNoteMaxCount, clock.now) > 0) {
        persist_note();
        changed = true;
    }
    if (changed) {
        bump();
    }
}

TodoAddStatus dashboard_todo_add(const char *text, const char *due_text)
{
    const DashboardClock clock = dashboard_clock_now();
    uint32_t due = 0;
    if (due_text && due_text[0]) {
        due = civil_parse_date(due_text, clock.today);
        if (due == 0) {
            return TodoAddStatus::kBadDue;
        }
    }
    ScopedSemaphoreLock lock(s_mutex);
    const TodoAddStatus status = todo_add(&s_data.todo, text, due);
    if (status == TodoAddStatus::kOk) {
        persist_todo();
        bump();
    }
    return status;
}

int dashboard_todo_set_done(const char *needle, bool done)
{
    const DashboardClock clock = dashboard_clock_now();
    ScopedSemaphoreLock lock(s_mutex);
    int index = -1;
    if (!needle || needle[0] == '\0') {
        for (int i = 0; i < s_data.todo.count; ++i) {
            if ((s_data.todo.items[i].done_date == 0) == done) {
                index = i;
                break;
            }
        }
    } else {
        index = todo_find(s_data.todo, needle);
    }
    if (index < 0 || !todo_set_done(&s_data.todo, index, done, clock.today)) {
        return -1;
    }
    persist_todo();
    bump();
    return index;
}

int dashboard_todo_remove(const char *needle)
{
    ScopedSemaphoreLock lock(s_mutex);
    const int index = todo_find(s_data.todo, needle);
    if (index < 0 || !todo_remove(&s_data.todo, index)) {
        return -1;
    }
    persist_todo();
    bump();
    return index;
}

DaysAddStatus dashboard_days_add(const char *name, const char *date_text)
{
    const DashboardClock clock = dashboard_clock_now();
    const uint32_t date = civil_parse_date(date_text, clock.today);
    if (date == 0) {
        return DaysAddStatus::kBadDate;
    }
    ScopedSemaphoreLock lock(s_mutex);
    const DaysAddStatus status = days_add(&s_data.days, name, date);
    if (status == DaysAddStatus::kOk) {
        persist_days();
        bump();
    }
    return status;
}

int dashboard_days_remove(const char *needle)
{
    ScopedSemaphoreLock lock(s_mutex);
    const int index = days_find(s_data.days, needle);
    if (index < 0 || !days_remove(&s_data.days, index)) {
        return -1;
    }
    persist_days();
    bump();
    return index;
}

bool dashboard_note_set(const char *text)
{
    const DashboardClock clock = dashboard_clock_now();
    if (!clock.valid) {
        return false; // 没有可靠时间就无法做置顶/过期判断
    }
    ScopedSemaphoreLock lock(s_mutex);
    if (!note_list_add(s_data.notes, kNoteMaxCount, text, clock.now)) {
        return false;
    }
    persist_note();
    bump();
    return true;
}

void dashboard_note_clear()
{
    ScopedSemaphoreLock lock(s_mutex);
    for (NoteState &n : s_data.notes) {
        note_clear(&n);
    }
    persist_note();
    bump();
}

void dashboard_note_mark_read()
{
    ScopedSemaphoreLock lock(s_mutex);
    if (!note_exists(s_data.notes[0]) || s_data.notes[0].read) {
        return;
    }
    note_mark_read(&s_data.notes[0]);
    persist_note();
    bump();
}

bool dashboard_water_log_cup()
{
    const DashboardClock clock = dashboard_clock_now();
    if (!clock.valid) {
        return false;
    }
    ScopedSemaphoreLock lock(s_mutex);
    if (!water_log_cup(&s_data.water, clock.today, clock.now)) {
        return false;
    }
    persist_water();
    bump();
    return true;
}

namespace {
constexpr int64_t kWaterPromptWindowSec = 60;
int64_t s_water_prompt_until = 0; // 仅内存，受 s_mutex 保护
} // namespace

bool dashboard_water_reminder_check(const DashboardClock &clock)
{
    if (!clock.valid) {
        return false;
    }
    ScopedSemaphoreLock lock(s_mutex);
    if (!s_ready || !water_reminder_due(s_data.water, clock.now, clock.hour, clock.minute)) {
        return false;
    }
    water_mark_reminded(&s_data.water, clock.now);
    s_water_prompt_until = clock.now + kWaterPromptWindowSec;
    bump();
    return true;
}

bool dashboard_water_press_consume()
{
    const DashboardClock clock = dashboard_clock_now();
    if (!clock.valid) {
        return false;
    }
    {
        ScopedSemaphoreLock lock(s_mutex);
        if (s_water_prompt_until <= clock.now) {
            return false;
        }
        s_water_prompt_until = 0;
    }
    (void)dashboard_water_log_cup();
    return true;
}

bool dashboard_water_undo()
{
    const DashboardClock clock = dashboard_clock_now();
    ScopedSemaphoreLock lock(s_mutex);
    if (!water_undo(&s_data.water, clock.now)) {
        return false;
    }
    persist_water();
    bump();
    return true;
}

bool dashboard_config_update(const DashboardConfig &config)
{
    if (!dashboard_config_valid(config)) {
        return false;
    }
    ScopedSemaphoreLock lock(s_mutex);
    s_data.config = config;
    persist_config();
    bump();
    return true;
}

bool dashboard_set_simple_mode(bool enabled)
{
    DashboardData data;
    dashboard_state_get(&data);
    data.config.simple_mode = enabled;
    return dashboard_config_update(data.config);
}

bool dashboard_set_news_enabled(bool enabled)
{
    DashboardData data;
    dashboard_state_get(&data);
    data.config.news_enabled = enabled;
    return dashboard_config_update(data.config);
}

bool dashboard_news_alt_source()
{
    ScopedSemaphoreLock lock(s_mutex);
    return s_ready && s_data.config.news_alt_source;
}

bool dashboard_set_news_alt_source(bool alt)
{
    DashboardData data;
    dashboard_state_get(&data);
    data.config.news_alt_source = alt;
    return dashboard_config_update(data.config);
}

uint8_t dashboard_pet_kind()
{
    ScopedSemaphoreLock lock(s_mutex);
    return s_ready ? s_data.config.pet_kind : 0;
}

bool dashboard_set_pet_kind(uint8_t kind)
{
    if (kind >= kPetKindCount) {
        return false;
    }
    DashboardData data;
    dashboard_state_get(&data);
    data.config.pet_kind = kind;
    return dashboard_config_update(data.config);
}

bool dashboard_set_pet_name(const char *name)
{
    DashboardData data;
    dashboard_state_get(&data);
    char trimmed[kPetNameMaxBytes + 1] = {};
    if (name && name[0]) {
        dashboard_trim_copy(trimmed, sizeof(trimmed), name);
    }
    strlcpy(data.config.pet_name, trimmed, sizeof(data.config.pet_name));
    return dashboard_config_update(data.config);
}

void dashboard_state_factory_reset()
{
    ScopedSemaphoreLock lock(s_mutex);
    s_data = DashboardData{};
    s_data.config = dashboard_config_default();
    s_water_prompt_until = 0;
    dashboard_storage::clear_all();
    bump();
}
