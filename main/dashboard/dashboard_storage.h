// 声明看板数据的 NVS 小 blob 读写（同一命名空间，内容相同则免写）。
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace dashboard_storage {
inline constexpr const char *kKeyTodo = "todo";
inline constexpr const char *kKeyDays = "days";
inline constexpr const char *kKeyNote = "note";
// 第 i 条留言的存储键：0 沿用旧键，其余 note1..note3。
inline const char *note_key(int i)
{
    static const char *const keys[] = {"note", "note1", "note2", "note3"};
    return keys[(i >= 0 && i < 4) ? i : 0];
}
inline constexpr const char *kKeyWater = "water";
inline constexpr const char *kKeyConfig = "cfg";

// 读到返回 true 并写出长度；不存在或出错返回 false。
bool load_blob(const char *key, uint8_t *buffer, size_t capacity, size_t *length);
bool save_blob(const char *key, const uint8_t *data, size_t length);
bool load_u32(const char *key, uint32_t *value);
bool save_u32(const char *key, uint32_t value);
// 恢复出厂：擦除整个命名空间。
bool clear_all();
} // namespace dashboard_storage
