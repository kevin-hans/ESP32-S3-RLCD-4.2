// 声明界面文案表：每条文案由 Str 标识，同时带中文和日语两个版本。
#pragma once

#include "app_language.h"

#include <stddef.h>
#include <stdint.h>

enum class Str : uint16_t {
#define I18N(id, zh, ja) id,
#include "i18n_strings.def"
#undef I18N
    kCount
};

inline constexpr size_t kStrCount = static_cast<size_t>(Str::kCount);

// 按指定语言取文案；id 越界返回空串而不是崩溃。返回的指针永远有效（常量区）。
const char *tr(Str id, Language language);
// 按当前语言取文案。
const char *tr(Str id);
// 标识名（如 "FbSaveFailed"），供测试按前缀检查长度约束；越界返回空串。
const char *i18n_id_name(Str id);
