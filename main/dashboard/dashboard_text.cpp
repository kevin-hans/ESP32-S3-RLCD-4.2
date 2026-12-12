// 实现看板使用的 UTF-8 文本小工具。
#include "dashboard_text.h"

#include <string.h>

namespace {
// 返回字符字节数；非法返回 0。
size_t char_len(const unsigned char *p, size_t remain)
{
    if (p[0] < 0x80) {
        return 1;
    }
    size_t n = 0;
    if ((p[0] & 0xe0) == 0xc0 && p[0] >= 0xc2) {
        n = 2;
    } else if ((p[0] & 0xf0) == 0xe0) {
        n = 3;
    } else if ((p[0] & 0xf8) == 0xf0 && p[0] <= 0xf4) {
        n = 4;
    } else {
        return 0;
    }
    if (n > remain) {
        return 0;
    }
    for (size_t i = 1; i < n; ++i) {
        if ((p[i] & 0xc0) != 0x80) {
            return 0;
        }
    }
    if (n == 3 && p[0] == 0xe0 && p[1] < 0xa0) {
        return 0;
    }
    return n;
}

bool is_space_at(const char *p, size_t *len)
{
    if (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
        *len = 1;
        return true;
    }
    if (static_cast<unsigned char>(p[0]) == 0xe3 && static_cast<unsigned char>(p[1]) == 0x80 &&
        static_cast<unsigned char>(p[2]) == 0x80) {
        *len = 3; // 全角空格
        return true;
    }
    return false;
}
} // namespace

size_t dashboard_utf8_char_count(const char *text)
{
    if (!text) {
        return 0;
    }
    const size_t len = strlen(text);
    size_t pos = 0;
    size_t count = 0;
    while (pos < len) {
        const size_t n = char_len(reinterpret_cast<const unsigned char *>(text) + pos, len - pos);
        if (n == 0) {
            return 0;
        }
        pos += n;
        ++count;
    }
    return count;
}

bool dashboard_has_control(const char *text)
{
    for (const unsigned char *p = reinterpret_cast<const unsigned char *>(text); p && *p; ++p) {
        if (*p < 0x20 || *p == 0x7f) {
            return true;
        }
    }
    return false;
}

void dashboard_trim_copy(char *out, size_t out_len, const char *text)
{
    if (!out || out_len == 0) {
        return;
    }
    out[0] = '\0';
    if (!text) {
        return;
    }
    size_t start = 0;
    size_t n = 0;
    while (text[start] && is_space_at(text + start, &n)) {
        start += n;
    }
    size_t end = strlen(text);
    while (end > start) {
        if (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\r' || text[end - 1] == '\n') {
            --end;
        } else if (end - start >= 3 && static_cast<unsigned char>(text[end - 3]) == 0xe3 &&
                   static_cast<unsigned char>(text[end - 2]) == 0x80 &&
                   static_cast<unsigned char>(text[end - 1]) == 0x80) {
            end -= 3;
        } else {
            break;
        }
    }
    size_t len = end - start;
    if (len > out_len - 1) {
        len = out_len - 1;
        // 回退到字符边界。
        while (len > 0 && (static_cast<unsigned char>(text[start + len]) & 0xc0) == 0x80) {
            --len;
        }
    }
    memcpy(out, text + start, len);
    out[len] = '\0';
}

size_t dashboard_truncate_chars(char *text, size_t max_chars)
{
    if (!text) {
        return 0;
    }
    const size_t len = strlen(text);
    size_t pos = 0;
    size_t count = 0;
    while (pos < len && count < max_chars) {
        const size_t n = char_len(reinterpret_cast<const unsigned char *>(text) + pos, len - pos);
        if (n == 0) {
            break;
        }
        pos += n;
        ++count;
    }
    text[pos] = '\0';
    return pos;
}
