// 实现多闹钟列表维护、到点判断和下次等待计算；全部是无硬件依赖的纯函数。
#include "alarm_list_policy.h"
#include "i18n.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

namespace {
constexpr int kDaysPerWeek = 7;
constexpr int64_t kMsPerMinute = 60LL * 1000;
constexpr int64_t kMsPerDay = 24LL * 60 * kMsPerMinute;
// 一周内最远的下一次触发是 7 天后的同一星期。
constexpr int kLookAheadDays = 7;
constexpr Str kWeekdayChars[kDaysPerWeek] = {
    Str::WeekdayShort0, Str::WeekdayShort1, Str::WeekdayShort2, Str::WeekdayShort3,
    Str::WeekdayShort4, Str::WeekdayShort5, Str::WeekdayShort6,
};

// Howard Hinnant 的 days_from_civil：公历日期转自 1970-01-01 起的天数。
int32_t days_from_civil(int year, unsigned month, unsigned day)
{
    year -= month <= 2 ? 1 : 0;
    const int era = (year >= 0 ? year : year - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(year - era * 400);
    const unsigned doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<int>(doe) - 719468;
}

int entry_minute_of_day(const AlarmEntry &entry)
{
    return entry.hour * 60 + entry.minute;
}

int weekday_after(int weekday, int days)
{
    return ((weekday + days) % kDaysPerWeek + kDaysPerWeek) % kDaysPerWeek;
}

bool entry_matches_time(const AlarmEntry &entry, int hour, int minute)
{
    return entry.hour == hour && entry.minute == minute;
}

bool id_in_use(const AlarmList &list, uint8_t id)
{
    for (int i = 0; i < list.count; ++i) {
        if (list.entries[i].id == id) {
            return true;
        }
    }
    return false;
}

uint8_t allocate_id(AlarmList *list)
{
    // 1..255 循环取值，跳过仍在使用的编号；容量只有 16，所以一定能找到。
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

bool entry_sorts_before(const AlarmEntry &a, const AlarmEntry &b)
{
    const int ta = entry_minute_of_day(a);
    const int tb = entry_minute_of_day(b);
    return ta != tb ? ta < tb : a.id < b.id;
}

// 新条目追加在末尾后，按 (时间, id) 把它挪到正确位置，让列表始终有序。
void settle_last_entry(AlarmList *list)
{
    int pos = list->count - 1;
    while (pos > 0 && entry_sorts_before(list->entries[pos], list->entries[pos - 1])) {
        const AlarmEntry swapped = list->entries[pos - 1];
        list->entries[pos - 1] = list->entries[pos];
        list->entries[pos] = swapped;
        --pos;
    }
}

void fill_entry(AlarmEntry *entry,
                uint8_t id,
                int hour,
                int minute,
                uint8_t mask,
                const char *label,
                int32_t armed_stamp)
{
    memset(entry, 0, sizeof(*entry));
    entry->id = id;
    entry->enabled = true;
    entry->hour = static_cast<uint8_t>(hour);
    entry->minute = static_cast<uint8_t>(minute);
    entry->weekday_mask = mask;
    entry->fired_stamp = armed_stamp;
    alarm_label_sanitize(label, entry->label, sizeof(entry->label));
}

int find_stale_once_index(const AlarmList &list)
{
    for (int i = 0; i < list.count; ++i) {
        if (!list.entries[i].enabled && list.entries[i].weekday_mask == kAlarmWeekdayOnce) {
            return i;
        }
    }
    return -1;
}

void remove_index(AlarmList *list, int index)
{
    for (int i = index; i + 1 < list->count; ++i) {
        list->entries[i] = list->entries[i + 1];
    }
    --list->count;
    memset(&list->entries[list->count], 0, sizeof(list->entries[list->count]));
}

bool is_utf8_continuation(unsigned char byte)
{
    return (byte & 0xC0) == 0x80;
}
} // namespace

void alarm_list_init(AlarmList *list)
{
    if (!list) {
        return;
    }
    memset(list, 0, sizeof(*list));
    list->next_id = 1;
}

AlarmLocalClock alarm_clock_from_tm(const struct tm &local, int millisecond)
{
    AlarmLocalClock clock = {};
    clock.day_number = days_from_civil(local.tm_year + 1900,
                                       static_cast<unsigned>(local.tm_mon + 1),
                                       static_cast<unsigned>(local.tm_mday));
    clock.weekday = static_cast<uint8_t>(((local.tm_wday % kDaysPerWeek) + kDaysPerWeek) % kDaysPerWeek);
    clock.minute_of_day = static_cast<uint16_t>(local.tm_hour * 60 + local.tm_min);
    clock.second = static_cast<uint8_t>(local.tm_sec);
    clock.millisecond = static_cast<uint16_t>(millisecond < 0 ? 0 : millisecond % 1000);
    return clock;
}

int32_t alarm_clock_stamp(const AlarmLocalClock &clock)
{
    return alarm_stamp(clock.day_number, clock.minute_of_day);
}

size_t alarm_label_sanitize(const char *in, char *out, size_t out_len)
{
    if (!out || out_len == 0) {
        return 0;
    }
    out[0] = '\0';
    if (!in) {
        return 0;
    }
    // 先跳过前导空白，再逐字节复制，把控制字符折成空格，最后去掉结尾空白。
    while (*in && (isspace(static_cast<unsigned char>(*in)) ||
                   static_cast<unsigned char>(*in) < 0x20)) {
        ++in;
    }
    size_t len = 0;
    for (; *in && len + 1 < out_len; ++in) {
        const unsigned char byte = static_cast<unsigned char>(*in);
        out[len++] = byte < 0x20 || byte == 0x7F ? ' ' : static_cast<char>(byte);
    }
    // 因容量不足而停下时，若下一个字节是后续字节，说明切到了多字节字符中间，
    // 必须把这个字符整个丢掉；若下一个字节是新字符的起点，则恰好落在边界上，无需回退。
    if (*in && is_utf8_continuation(static_cast<unsigned char>(*in))) {
        while (len > 0 && is_utf8_continuation(static_cast<unsigned char>(out[len - 1]))) {
            --len;
        }
        if (len > 0 && static_cast<unsigned char>(out[len - 1]) >= 0xC0) {
            --len;
        }
    }
    while (len > 0 && out[len - 1] == ' ') {
        --len;
    }
    out[len] = '\0';
    return len;
}

bool alarm_time_fields_valid(int hour, int minute)
{
    return hour >= 0 && hour < 24 && minute >= 0 && minute < 60;
}

bool alarm_weekday_mask_valid(uint8_t mask)
{
    return (mask & ~kAlarmWeekdayAll) == 0;
}

bool alarm_weekday_allows(uint8_t mask, int weekday)
{
    if (mask == kAlarmWeekdayOnce) {
        return true;
    }
    if (weekday < 0 || weekday >= kDaysPerWeek) {
        return false;
    }
    return (mask & (1U << weekday)) != 0;
}

namespace {
// 只追加完整的字符串；放不下就一个字节也不写，保证 UTF-8 不被截成半个字符。
bool append_whole(char *out, size_t out_len, size_t *used, const char *text)
{
    const size_t len = strlen(text);
    if (*used + len + 1 > out_len) {
        return false;
    }
    memcpy(out + *used, text, len + 1);
    *used += len;
    return true;
}
} // namespace

void alarm_repeat_text(uint8_t mask, char *out, size_t out_len)
{
    if (!out || out_len == 0) {
        return;
    }
    out[0] = '\0';
    size_t used = 0;
    if (mask == kAlarmWeekdayOnce) {
        append_whole(out, out_len, &used, tr(Str::AlarmRepeatOnce));
    } else if (mask == kAlarmWeekdayAll) {
        append_whole(out, out_len, &used, tr(Str::AlarmRepeatDaily));
    } else if (mask == kAlarmWeekdayWorkdays) {
        append_whole(out, out_len, &used, tr(Str::AlarmRepeatWorkdays));
    } else if (mask == kAlarmWeekdayWeekend) {
        append_whole(out, out_len, &used, tr(Str::AlarmRepeatWeekend));
    } else if (append_whole(out, out_len, &used, tr(Str::AlarmRepeatWeekPrefix))) {
        // 习惯顺序：周一到周日，所以日(0)放最后。
        for (int step = 1; step <= kDaysPerWeek; ++step) {
            const int day = step % kDaysPerWeek;
            if ((mask & (1U << day)) != 0 && !append_whole(out, out_len, &used, tr(kWeekdayChars[day]))) {
                break;
            }
        }
    }
}

AlarmAddResult alarm_list_add(AlarmList *list,
                              int hour,
                              int minute,
                              uint8_t weekday_mask,
                              const char *label,
                              int32_t armed_stamp)
{
    AlarmAddResult result;
    if (!list || !alarm_time_fields_valid(hour, minute) || !alarm_weekday_mask_valid(weekday_mask) ||
        list->count > kAlarmMaxCount) {
        return result;
    }
    for (int i = 0; i < list->count; ++i) {
        AlarmEntry &existing = list->entries[i];
        if (entry_matches_time(existing, hour, minute) && existing.weekday_mask == weekday_mask) {
            char sanitized[kAlarmLabelLen] = {};
            alarm_label_sanitize(label, sanitized, sizeof(sanitized));
            // 重复下达同一条命令时不覆盖已有 label，除非这次明确给了新的 label。
            if (sanitized[0] != '\0') {
                memcpy(existing.label, sanitized, sizeof(existing.label));
            }
            existing.enabled = true;
            existing.fired_stamp = armed_stamp;
            result.status = AlarmAddStatus::kUpdatedExisting;
            result.id = existing.id;
            return result;
        }
    }
    if (list->count < kAlarmMaxCount) {
        const uint8_t id = allocate_id(list);
        if (id == 0) {
            return result;
        }
        fill_entry(&list->entries[list->count], id, hour, minute, weekday_mask, label, armed_stamp);
        ++list->count;
        settle_last_entry(list);
        result.status = AlarmAddStatus::kAdded;
        result.id = id;
        return result;
    }
    const int stale = find_stale_once_index(*list);
    if (stale < 0) {
        result.status = AlarmAddStatus::kListFull;
        return result;
    }
    remove_index(list, stale);
    const uint8_t id = allocate_id(list);
    if (id == 0) {
        return result;
    }
    fill_entry(&list->entries[list->count], id, hour, minute, weekday_mask, label, armed_stamp);
    ++list->count;
    settle_last_entry(list);
    result.status = AlarmAddStatus::kReplacedStale;
    result.id = id;
    return result;
}

const AlarmEntry *alarm_list_find(const AlarmList &list, uint8_t id)
{
    for (int i = 0; i < list.count && i < kAlarmMaxCount; ++i) {
        if (list.entries[i].id == id) {
            return &list.entries[i];
        }
    }
    return nullptr;
}

bool alarm_list_remove(AlarmList *list, uint8_t id)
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

bool alarm_list_set_enabled(AlarmList *list, uint8_t id, bool enabled, int32_t armed_stamp)
{
    if (!list) {
        return false;
    }
    for (int i = 0; i < list->count; ++i) {
        AlarmEntry &entry = list->entries[i];
        if (entry.id == id) {
            if (enabled && !entry.enabled) {
                // 重新启用时重新上膛，避免立刻补响一个已经过去的计划。
                entry.fired_stamp = armed_stamp;
            }
            entry.enabled = enabled;
            return true;
        }
    }
    return false;
}

void alarm_list_clear(AlarmList *list)
{
    if (!list) {
        return;
    }
    const uint8_t next_id = list->next_id;
    alarm_list_init(list);
    list->next_id = next_id == 0 ? 1 : next_id;
}

int alarm_list_enabled_count(const AlarmList &list)
{
    int count = 0;
    for (int i = 0; i < list.count && i < kAlarmMaxCount; ++i) {
        if (list.entries[i].enabled) {
            ++count;
        }
    }
    return count;
}

bool alarm_entry_due(const AlarmEntry &entry, const AlarmLocalClock &now)
{
    // 尚未上膛的条目（时间还不可信）不触发，避免校时后补响很久以前的计划。
    if (!entry.enabled || entry.fired_stamp == kAlarmStampNever) {
        return false;
    }
    const int32_t now_stamp = alarm_clock_stamp(now);
    // 只需看今天和昨天：宽限期最多跨过一次午夜。
    for (int back = 0; back <= 1; ++back) {
        if (!alarm_weekday_allows(entry.weekday_mask, weekday_after(now.weekday, -back))) {
            continue;
        }
        const int32_t scheduled = alarm_stamp(now.day_number - back, entry_minute_of_day(entry));
        if (scheduled > now_stamp || now_stamp - scheduled > kAlarmGraceMinutes) {
            continue;
        }
        if (scheduled > entry.fired_stamp) {
            return true;
        }
    }
    return false;
}

int alarm_list_collect_due(const AlarmList &list,
                           const AlarmLocalClock &now,
                           uint8_t *indices,
                           size_t capacity)
{
    if (!indices) {
        return 0;
    }
    int count = 0;
    for (int i = 0; i < list.count && i < kAlarmMaxCount; ++i) {
        if (static_cast<size_t>(count) < capacity && alarm_entry_due(list.entries[i], now)) {
            indices[count++] = static_cast<uint8_t>(i);
        }
    }
    return count;
}

void alarm_list_mark_fired(AlarmList *list, const uint8_t *indices, int count, int32_t now_stamp)
{
    if (!list || !indices) {
        return;
    }
    for (int i = 0; i < count; ++i) {
        if (indices[i] >= list->count) {
            continue;
        }
        AlarmEntry &entry = list->entries[indices[i]];
        entry.fired_stamp = now_stamp;
        if (entry.weekday_mask == kAlarmWeekdayOnce) {
            entry.enabled = false;
        }
    }
}

void alarm_list_arm_unarmed(AlarmList *list, int32_t now_stamp)
{
    if (!list) {
        return;
    }
    for (int i = 0; i < list->count && i < kAlarmMaxCount; ++i) {
        AlarmEntry &entry = list->entries[i];
        if (entry.enabled && entry.fired_stamp == kAlarmStampNever) {
            entry.fired_stamp = now_stamp;
        }
    }
}

int64_t alarm_list_next_wait_ms(const AlarmList &list, const AlarmLocalClock &now)
{
    const int32_t now_stamp = alarm_clock_stamp(now);
    const int64_t elapsed_in_minute_ms = now.second * 1000LL + now.millisecond;
    int64_t best = -1;
    for (int i = 0; i < list.count && i < kAlarmMaxCount; ++i) {
        const AlarmEntry &entry = list.entries[i];
        if (!entry.enabled) {
            continue;
        }
        for (int ahead = 0; ahead <= kLookAheadDays; ++ahead) {
            if (!alarm_weekday_allows(entry.weekday_mask, weekday_after(now.weekday, ahead))) {
                continue;
            }
            const int32_t scheduled =
                alarm_stamp(now.day_number + ahead, entry_minute_of_day(entry));
            // 已经过去或已处理的计划不再等待；正处于宽限期内的由 collect_due 负责。
            if (scheduled <= now_stamp || scheduled <= entry.fired_stamp) {
                continue;
            }
            const int64_t wait = static_cast<int64_t>(scheduled - now_stamp) * kMsPerMinute -
                                 elapsed_in_minute_ms;
            if (best < 0 || wait < best) {
                best = wait;
            }
            break; // 同一条目更远的日子只会更晚
        }
    }
    return best;
}

bool alarm_list_targets_minute_after(const AlarmList &list,
                                     const AlarmLocalClock &now,
                                     uint32_t delay_ms)
{
    if (delay_ms == 0) {
        return false;
    }
    const int64_t elapsed_ms =
        now.minute_of_day * kMsPerMinute + now.second * 1000LL + now.millisecond;
    const int64_t total_ms = elapsed_ms + static_cast<int64_t>(delay_ms);
    const int64_t days_ahead = total_ms / kMsPerDay;
    const int delayed_minute = static_cast<int>((total_ms % kMsPerDay) / kMsPerMinute);
    const int delayed_weekday = weekday_after(now.weekday, static_cast<int>(days_ahead % kDaysPerWeek));
    const int64_t delayed_day = now.day_number + days_ahead;
    for (int i = 0; i < list.count && i < kAlarmMaxCount; ++i) {
        const AlarmEntry &entry = list.entries[i];
        if (!entry.enabled || entry_minute_of_day(entry) != delayed_minute) {
            continue;
        }
        if (entry.weekday_mask == kAlarmWeekdayOnce) {
            // 单次闹钟的下一次触发：今天（若该分钟尚未过去）或明天。
            const int64_t occurrence_day =
                entry_minute_of_day(entry) >= now.minute_of_day ? now.day_number : now.day_number + 1;
            if (occurrence_day == delayed_day) {
                return true;
            }
        } else if (alarm_weekday_allows(entry.weekday_mask, delayed_weekday)) {
            return true;
        }
    }
    return false;
}
