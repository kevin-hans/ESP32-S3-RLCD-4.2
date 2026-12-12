// 实现待办清单的校验、排序分页和编解码。
#include "dashboard_todo.h"

#include "dashboard_date.h"
#include "dashboard_text.h"

#include <string.h>

namespace {
void copy_trimmed(char *out, size_t out_len, const char *text)
{
    dashboard_trim_copy(out, out_len, text);
}

bool is_due_today(const TodoItem &item, uint32_t today)
{
    return item.done_date == 0 && item.due != 0 && item.due <= today;
}
} // namespace

bool todo_text_valid(const char *text)
{
    // 缓冲要比上限大，否则超长文本会在去空白时被悄悄截短后蒙混过关。
    char trimmed[kTodoTextMaxBytes + 64];
    if (!text || strlen(text) >= sizeof(trimmed)) {
        return false;
    }
    dashboard_trim_copy(trimmed, sizeof(trimmed), text);
    const size_t chars = dashboard_utf8_char_count(trimmed);
    return strlen(trimmed) > 0 && chars >= 1 && chars <= kTodoTextMaxChars && !dashboard_has_control(trimmed);
}

TodoAddStatus todo_add(TodoList *list, const char *text, uint32_t due)
{
    if (!list || !todo_text_valid(text)) {
        return TodoAddStatus::kInvalidText;
    }
    if (due != 0 && !civil_date_unpack(due, nullptr)) {
        return TodoAddStatus::kBadDue;
    }
    if (list->count >= kTodoMaxItems) {
        return TodoAddStatus::kFull;
    }
    TodoItem &item = list->items[list->count];
    item = TodoItem{};
    copy_trimmed(item.text, sizeof(item.text), text);
    item.due = due;
    ++list->count;
    return TodoAddStatus::kOk;
}

bool todo_set_done(TodoList *list, int index, bool done, uint32_t today)
{
    if (!list || index < 0 || index >= list->count) {
        return false;
    }
    list->items[index].done_date = done ? (today ? today : 1) : 0;
    return true;
}

bool todo_remove(TodoList *list, int index)
{
    if (!list || index < 0 || index >= list->count) {
        return false;
    }
    for (int i = index; i + 1 < list->count; ++i) {
        list->items[i] = list->items[i + 1];
    }
    list->items[--list->count] = TodoItem{};
    return true;
}

int todo_find(const TodoList &list, const char *needle)
{
    char key[kTodoTextMaxBytes + 1];
    dashboard_trim_copy(key, sizeof(key), needle ? needle : "");
    if (key[0] == '\0') {
        return -1;
    }
    for (int i = 0; i < list.count; ++i) {
        if (strstr(list.items[i].text, key)) {
            return i;
        }
    }
    return -1;
}

int todo_clear_done_before(TodoList *list, uint32_t today)
{
    if (!list) {
        return 0;
    }
    int removed = 0;
    for (int i = list->count - 1; i >= 0; --i) {
        if (list->items[i].done_date != 0 && list->items[i].done_date < today) {
            todo_remove(list, i);
            ++removed;
        }
    }
    return removed;
}

int todo_undone_count(const TodoList &list)
{
    int n = 0;
    for (int i = 0; i < list.count; ++i) {
        n += list.items[i].done_date == 0;
    }
    return n;
}

int todo_done_count(const TodoList &list)
{
    return list.count - todo_undone_count(list);
}

int todo_page_count(const TodoList &list)
{
    const int undone = todo_undone_count(list);
    return undone <= 0 ? 1 : (undone + kTodoRowsPerPage - 1) / kTodoRowsPerPage;
}

int todo_page_rows(const TodoList &list, uint32_t today, int page, TodoRow out[kTodoRowsPerPage])
{
    for (int i = 0; i < kTodoRowsPerPage; ++i) {
        out[i] = TodoRow{};
    }
    // 排序：今天到期（含逾期）的未完成项 > 其他未完成项（存储顺序）。
    int order[kTodoMaxItems];
    int n = 0;
    for (int i = 0; i < list.count; ++i) {
        if (is_due_today(list.items[i], today)) {
            order[n++] = i;
        }
    }
    for (int i = 0; i < list.count; ++i) {
        if (list.items[i].done_date == 0 && !is_due_today(list.items[i], today)) {
            order[n++] = i;
        }
    }
    const int pages = todo_page_count(list);
    if (page < 0 || page >= pages) {
        return 0;
    }
    int rows = 0;
    for (int i = page * kTodoRowsPerPage; i < n && rows < kTodoRowsPerPage; ++i) {
        out[rows].index = order[i];
        out[rows].kind = is_due_today(list.items[order[i]], today) ? TodoRowKind::kDueToday : TodoRowKind::kNormal;
        ++rows;
    }
    if (page == pages - 1) {
        for (int i = 0; i < list.count && rows < kTodoRowsPerPage; ++i) {
            if (list.items[i].done_date != 0) {
                out[rows].index = i;
                out[rows].kind = TodoRowKind::kDone;
                ++rows;
            }
        }
    }
    return rows;
}

namespace {
void put_u32(uint8_t *p, uint32_t v)
{
    p[0] = v & 0xff;
    p[1] = (v >> 8) & 0xff;
    p[2] = (v >> 16) & 0xff;
    p[3] = (v >> 24) & 0xff;
}

uint32_t get_u32(const uint8_t *p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24);
}
} // namespace

size_t todo_encode(const TodoList &list, uint8_t *out, size_t capacity)
{
    if (!out || list.count < 0 || list.count > kTodoMaxItems || capacity < 2) {
        return 0;
    }
    size_t pos = 0;
    out[pos++] = kTodoCodecVersion;
    out[pos++] = static_cast<uint8_t>(list.count);
    for (int i = 0; i < list.count; ++i) {
        const size_t len = strlen(list.items[i].text);
        if (pos + 9 + len > capacity) {
            return 0;
        }
        put_u32(out + pos, list.items[i].due);
        put_u32(out + pos + 4, list.items[i].done_date);
        out[pos + 8] = static_cast<uint8_t>(len);
        memcpy(out + pos + 9, list.items[i].text, len);
        pos += 9 + len;
    }
    return pos;
}

bool todo_decode(const uint8_t *data, size_t length, TodoList *out)
{
    if (!data || !out || length < 2 || data[0] != kTodoCodecVersion || data[1] > kTodoMaxItems) {
        return false;
    }
    TodoList parsed;
    size_t pos = 2;
    for (int i = 0; i < data[1]; ++i) {
        if (pos + 9 > length) {
            return false;
        }
        const uint32_t due = get_u32(data + pos);
        const uint32_t done = get_u32(data + pos + 4);
        const size_t len = data[pos + 8];
        if (len == 0 || len > kTodoTextMaxBytes || pos + 9 + len > length) {
            return false;
        }
        if ((due != 0 && !civil_date_unpack(due, nullptr)) || (done != 0 && done != 1 && !civil_date_unpack(done, nullptr))) {
            return false;
        }
        TodoItem &item = parsed.items[parsed.count++];
        memcpy(item.text, data + pos + 9, len);
        item.text[len] = '\0';
        if (!todo_text_valid(item.text)) {
            return false;
        }
        item.due = due;
        item.done_date = done;
        pos += 9 + len;
    }
    if (pos != length) {
        return false;
    }
    *out = parsed;
    return true;
}
