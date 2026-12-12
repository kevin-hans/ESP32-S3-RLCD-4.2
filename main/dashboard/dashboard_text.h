// 声明看板使用的 UTF-8 文本小工具（字符计数、去空白、控制字符检测）。
#pragma once

#include <stddef.h>

// 字符数；非法 UTF-8 返回 0。
size_t dashboard_utf8_char_count(const char *text);
bool dashboard_has_control(const char *text);
// 复制并去掉首尾空白（含全角空格），超长时在字符边界截断。
void dashboard_trim_copy(char *out, size_t out_len, const char *text);
// 把文本截成最多 max_chars 个字符，超出时以“…”不可用，直接截断。返回结果字节数。
size_t dashboard_truncate_chars(char *text, size_t max_chars);
