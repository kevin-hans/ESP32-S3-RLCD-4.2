// 声明语音便签：一条最近的留言，新留言置顶 30 秒，完整显示过一次才算已读，24 小时后过期，纯逻辑。
#pragma once

#include <stddef.h>
#include <stdint.h>

inline constexpr size_t kNoteMaxChars = 40;
inline constexpr size_t kNoteMaxBytes = kNoteMaxChars * 3;
inline constexpr int kNoteMaxCount = 4; // 最多同时保留 4 条留言，最新的在最前面
inline constexpr int kNotePinSec = 30;
inline constexpr int kNoteExpireSec = 24 * 60 * 60;
inline constexpr uint8_t kNoteCodecVersion = 1;
inline constexpr size_t kNoteCodecMaxBytes = 1 + 8 + 1 + 1 + kNoteMaxBytes;

struct NoteState {
    char text[kNoteMaxBytes + 1] = {};
    int64_t created_epoch = 0;
    bool read = false;
};

// 设置新留言（覆盖旧的）。文本去空白后 1..40 个字符。
bool note_set(NoteState *note, const char *text, int64_t now);
void note_clear(NoteState *note);
bool note_exists(const NoteState &note);
// 未过期且有内容。
bool note_visible(const NoteState &note, int64_t now);
// 新留言且未读时，创建后 30 秒内置顶。
bool note_pinned(const NoteState &note, int64_t now);
// 轮播里完整显示过一次后标记已读。
void note_mark_read(NoteState *note);
// 右上角 ✎ 图标：存在可见且未读的留言。
bool note_unread(const NoteState &note, int64_t now);

// 多条留言：新留言插到最前，满了就挤掉最旧的。
bool note_list_add(NoteState *list, int count, const char *text, int64_t now);
// 清掉已过期的留言并把剩下的靠前排好，返回清掉的条数。
int note_list_purge(NoteState *list, int count, int64_t now);
// 可见留言条数。
int note_list_visible_count(const NoteState *list, int count, int64_t now);
// 任意一条可见且未读。
bool note_list_any_unread(const NoteState *list, int count, int64_t now);

size_t note_encode(const NoteState &note, uint8_t *out, size_t capacity);
bool note_decode(const uint8_t *data, size_t length, NoteState *out);
