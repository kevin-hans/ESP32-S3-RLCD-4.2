// 声明待办清单：数据模型、显示分页规则和 NVS blob 编解码，纯逻辑。
#pragma once

#include <stddef.h>
#include <stdint.h>

inline constexpr int kTodoMaxItems = 16;
inline constexpr size_t kTodoTextMaxChars = 16;
inline constexpr size_t kTodoTextMaxBytes = kTodoTextMaxChars * 3;
inline constexpr int kTodoRowsPerPage = 4;
inline constexpr uint8_t kTodoCodecVersion = 1;
inline constexpr size_t kTodoRecordMaxBytes = 4 + 4 + 1 + kTodoTextMaxBytes;
inline constexpr size_t kTodoCodecMaxBytes = 2 + kTodoMaxItems * kTodoRecordMaxBytes;

struct TodoItem {
    char text[kTodoTextMaxBytes + 1] = {};
    uint32_t due = 0;       // yyyymmdd，0 = 无截止日
    uint32_t done_date = 0; // 完成当天的 yyyymmdd，0 = 未完成
};

struct TodoList {
    int count = 0;
    TodoItem items[kTodoMaxItems] = {};
};

enum class TodoAddStatus { kOk, kInvalidText, kFull, kBadDue };
enum class TodoRowKind { kNormal, kDueToday, kDone };

struct TodoRow {
    int index = -1; // TodoList::items 下标
    TodoRowKind kind = TodoRowKind::kNormal;
};

// 文本：合法 UTF-8，去首尾空白后 1..16 个字符，不含控制字符。
bool todo_text_valid(const char *text);
TodoAddStatus todo_add(TodoList *list, const char *text, uint32_t due);
// 1 起的序号（按“未完成在前”的显示顺序以外，这里按存储顺序）。
bool todo_set_done(TodoList *list, int index, bool done, uint32_t today);
bool todo_remove(TodoList *list, int index);
// 按文本（子串）匹配第一条，返回下标，找不到返回 -1。
int todo_find(const TodoList &list, const char *needle);
// 删除完成日期早于 today 的已完成项，返回删除数。
int todo_clear_done_before(TodoList *list, uint32_t today);

int todo_undone_count(const TodoList &list);
int todo_done_count(const TodoList &list);
// 显示页数：未完成项每页 4 行（今天到期的排最前），至少 1 页。
int todo_page_count(const TodoList &list);
// 取一页的行；已完成项只填最后一页的空位。返回行数（<=4）。
int todo_page_rows(const TodoList &list, uint32_t today, int page, TodoRow out[kTodoRowsPerPage]);

size_t todo_encode(const TodoList &list, uint8_t *out, size_t capacity);
bool todo_decode(const uint8_t *data, size_t length, TodoList *out);
