// 实现倒数日的校验、排序和编解码。
#include "dashboard_days.h"

#include "dashboard_date.h"
#include "dashboard_text.h"

#include <limits.h>
#include <string.h>

bool days_name_valid(const char *name)
{
    char trimmed[kDaysNameMaxBytes + 64];
    if (!name || strlen(name) >= sizeof(trimmed)) {
        return false;
    }
    dashboard_trim_copy(trimmed, sizeof(trimmed), name);
    const size_t chars = dashboard_utf8_char_count(trimmed);
    return chars >= 1 && chars <= kDaysNameMaxChars && !dashboard_has_control(trimmed);
}

DaysAddStatus days_add(DaysList *list, const char *name, uint32_t date)
{
    if (!list || !days_name_valid(name)) {
        return DaysAddStatus::kInvalidName;
    }
    if (!civil_date_unpack(date, nullptr)) {
        return DaysAddStatus::kBadDate;
    }
    char key[kDaysNameMaxBytes + 1];
    dashboard_trim_copy(key, sizeof(key), name);
    for (int i = 0; i < list->count; ++i) {
        if (strcmp(list->items[i].name, key) == 0) {
            if (list->items[i].date == date) {
                return DaysAddStatus::kDuplicate;
            }
            list->items[i].date = date;
            return DaysAddStatus::kOk;
        }
    }
    if (list->count >= kDaysMaxItems) {
        return DaysAddStatus::kFull;
    }
    DaysItem &item = list->items[list->count++];
    item = DaysItem{};
    strlcpy(item.name, key, sizeof(item.name));
    item.date = date;
    return DaysAddStatus::kOk;
}

bool days_remove(DaysList *list, int index)
{
    if (!list || index < 0 || index >= list->count) {
        return false;
    }
    for (int i = index; i + 1 < list->count; ++i) {
        list->items[i] = list->items[i + 1];
    }
    list->items[--list->count] = DaysItem{};
    return true;
}

int days_find(const DaysList &list, const char *needle)
{
    char key[kDaysNameMaxBytes + 1];
    dashboard_trim_copy(key, sizeof(key), needle ? needle : "");
    if (key[0] == '\0') {
        return -1;
    }
    for (int i = 0; i < list.count; ++i) {
        if (strstr(list.items[i].name, key)) {
            return i;
        }
    }
    return -1;
}

int32_t days_remaining(const DaysItem &item, uint32_t today)
{
    return civil_days_between(today, item.date);
}

int days_purge_past(DaysList *list, uint32_t today)
{
    if (!list) {
        return 0;
    }
    int removed = 0;
    for (int i = list->count - 1; i >= 0; --i) {
        const int32_t left = days_remaining(list->items[i], today);
        if (left != INT32_MIN && left < 0) {
            days_remove(list, i);
            ++removed;
        }
    }
    return removed;
}

int days_sorted_indices(const DaysList &list, uint32_t today, int out[kDaysMaxItems])
{
    int n = 0;
    for (int i = 0; i < list.count; ++i) {
        const int32_t left = days_remaining(list.items[i], today);
        if (left == INT32_MIN || left < 0) {
            continue;
        }
        int pos = n++;
        while (pos > 0 && days_remaining(list.items[out[pos - 1]], today) > left) {
            out[pos] = out[pos - 1];
            --pos;
        }
        out[pos] = i;
    }
    return n;
}

size_t days_encode(const DaysList &list, uint8_t *out, size_t capacity)
{
    if (!out || list.count < 0 || list.count > kDaysMaxItems || capacity < 2) {
        return 0;
    }
    size_t pos = 0;
    out[pos++] = kDaysCodecVersion;
    out[pos++] = static_cast<uint8_t>(list.count);
    for (int i = 0; i < list.count; ++i) {
        const size_t len = strlen(list.items[i].name);
        if (pos + 5 + len > capacity) {
            return 0;
        }
        const uint32_t d = list.items[i].date;
        out[pos] = d & 0xff;
        out[pos + 1] = (d >> 8) & 0xff;
        out[pos + 2] = (d >> 16) & 0xff;
        out[pos + 3] = (d >> 24) & 0xff;
        out[pos + 4] = static_cast<uint8_t>(len);
        memcpy(out + pos + 5, list.items[i].name, len);
        pos += 5 + len;
    }
    return pos;
}

bool days_decode(const uint8_t *data, size_t length, DaysList *out)
{
    if (!data || !out || length < 2 || data[0] != kDaysCodecVersion || data[1] > kDaysMaxItems) {
        return false;
    }
    DaysList parsed;
    size_t pos = 2;
    for (int i = 0; i < data[1]; ++i) {
        if (pos + 5 > length) {
            return false;
        }
        const uint32_t d = data[pos] | (data[pos + 1] << 8) | (data[pos + 2] << 16) |
                           (static_cast<uint32_t>(data[pos + 3]) << 24);
        const size_t len = data[pos + 4];
        if (len == 0 || len > kDaysNameMaxBytes || pos + 5 + len > length || !civil_date_unpack(d, nullptr)) {
            return false;
        }
        DaysItem &item = parsed.items[parsed.count++];
        memcpy(item.name, data + pos + 5, len);
        item.name[len] = '\0';
        if (!days_name_valid(item.name)) {
            return false;
        }
        item.date = d;
        pos += 5 + len;
    }
    if (pos != length) {
        return false;
    }
    *out = parsed;
    return true;
}
