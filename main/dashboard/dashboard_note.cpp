// 实现语音便签的校验、置顶/已读/过期规则和编解码。
#include "dashboard_note.h"

#include "dashboard_text.h"

#include <string.h>

bool note_set(NoteState *note, const char *text, int64_t now)
{
    char trimmed[kNoteMaxBytes + 64];
    if (!note || !text || strlen(text) >= sizeof(trimmed) || now <= 0) {
        return false;
    }
    dashboard_trim_copy(trimmed, sizeof(trimmed), text);
    const size_t chars = dashboard_utf8_char_count(trimmed);
    if (chars < 1 || chars > kNoteMaxChars || dashboard_has_control(trimmed)) {
        return false;
    }
    *note = NoteState{};
    strlcpy(note->text, trimmed, sizeof(note->text));
    note->created_epoch = now;
    return true;
}

void note_clear(NoteState *note)
{
    if (note) {
        *note = NoteState{};
    }
}

bool note_exists(const NoteState &note)
{
    return note.text[0] != '\0' && note.created_epoch > 0;
}

bool note_visible(const NoteState &note, int64_t now)
{
    return note_exists(note) && now >= note.created_epoch && now - note.created_epoch < kNoteExpireSec;
}

bool note_pinned(const NoteState &note, int64_t now)
{
    return note_visible(note, now) && !note.read && now - note.created_epoch < kNotePinSec;
}

void note_mark_read(NoteState *note)
{
    if (note && note_exists(*note)) {
        note->read = true;
    }
}

bool note_unread(const NoteState &note, int64_t now)
{
    return note_visible(note, now) && !note.read;
}

bool note_list_add(NoteState *list, int count, const char *text, int64_t now)
{
    if (!list || count < 1) {
        return false;
    }
    NoteState fresh;
    if (!note_set(&fresh, text, now)) {
        return false;
    }
    for (int i = count - 1; i > 0; --i) {
        list[i] = list[i - 1];
    }
    list[0] = fresh;
    return true;
}

int note_list_purge(NoteState *list, int count, int64_t now)
{
    if (!list) {
        return 0;
    }
    int removed = 0;
    int out = 0;
    for (int i = 0; i < count; ++i) {
        if (note_visible(list[i], now)) {
            if (out != i) {
                list[out] = list[i];
            }
            ++out;
        } else if (note_exists(list[i]) && now > list[i].created_epoch) {
            ++removed; // 已过期
        } else if (note_exists(list[i])) {
            if (out != i) {
                list[out] = list[i]; // 时钟倒退等暂时不可见：保留
            }
            ++out;
        }
    }
    for (int i = out; i < count; ++i) {
        list[i] = NoteState{};
    }
    return removed;
}

int note_list_visible_count(const NoteState *list, int count, int64_t now)
{
    int n = 0;
    for (int i = 0; list && i < count; ++i) {
        n += note_visible(list[i], now) ? 1 : 0;
    }
    return n;
}

bool note_list_any_unread(const NoteState *list, int count, int64_t now)
{
    for (int i = 0; list && i < count; ++i) {
        if (note_unread(list[i], now)) {
            return true;
        }
    }
    return false;
}

size_t note_encode(const NoteState &note, uint8_t *out, size_t capacity)
{
    const size_t len = strlen(note.text);
    if (!out || len > kNoteMaxBytes || capacity < 1 + 8 + 1 + 1 + len) {
        return 0;
    }
    size_t pos = 0;
    out[pos++] = kNoteCodecVersion;
    for (int i = 0; i < 8; ++i) {
        out[pos++] = static_cast<uint8_t>((static_cast<uint64_t>(note.created_epoch) >> (8 * i)) & 0xff);
    }
    out[pos++] = note.read ? 1 : 0;
    out[pos++] = static_cast<uint8_t>(len);
    memcpy(out + pos, note.text, len);
    return pos + len;
}

bool note_decode(const uint8_t *data, size_t length, NoteState *out)
{
    if (!data || !out || length < 11 || data[0] != kNoteCodecVersion) {
        return false;
    }
    uint64_t epoch = 0;
    for (int i = 0; i < 8; ++i) {
        epoch |= static_cast<uint64_t>(data[1 + i]) << (8 * i);
    }
    const size_t len = data[10];
    if (data[9] > 1 || len > kNoteMaxBytes || length != 11 + len || epoch > 0x7fffffffffffffffULL) {
        return false;
    }
    NoteState parsed;
    memcpy(parsed.text, data + 11, len);
    parsed.text[len] = '\0';
    parsed.created_epoch = static_cast<int64_t>(epoch);
    parsed.read = data[9] != 0;
    if (len > 0) {
        const size_t chars = dashboard_utf8_char_count(parsed.text);
        if (chars < 1 || chars > kNoteMaxChars || dashboard_has_control(parsed.text)) {
            return false;
        }
    }
    *out = parsed;
    return true;
}
