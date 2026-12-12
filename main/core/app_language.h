// 声明界面语言枚举和当前语言状态，供界面、网络和语音按同一语言取文案。
#pragma once

#include <stdint.h>
#include <string.h>

enum class Language : uint8_t {
    kZh = 0, // 简体中文，也是出厂默认
    kJa = 1, // 日语
};

inline constexpr uint8_t kLanguageCount = 2;

// NVS 里存的是 uint8；超出范围（损坏或将来版本写入）一律回落到中文。
constexpr Language language_from_stored(uint8_t value)
{
    return value < kLanguageCount ? static_cast<Language>(value) : Language::kZh;
}

constexpr bool language_stored_valid(uint8_t value)
{
    return value < kLanguageCount;
}

// 对外接口使用的语言代码（QWeather 的 lang 参数等）。
constexpr const char *language_api_code(Language language)
{
    return language == Language::kJa ? "ja" : "zh";
}

// 解析 language_api_code 的逆运算；只接受 "zh" / "ja"。无法识别时返回 false 且 out 不变。
inline bool language_from_api_code(const char *code, Language *out)
{
    if (!code || !out) {
        return false;
    }
    if (strcmp(code, "zh") == 0) {
        *out = Language::kZh;
        return true;
    }
    if (strcmp(code, "ja") == 0) {
        *out = Language::kJa;
        return true;
    }
    return false;
}

// 循环切换到下一种语言（设置菜单按一次切换一次）。
constexpr Language language_next(Language current)
{
    return static_cast<Language>((static_cast<uint8_t>(current) + 1U) % kLanguageCount);
}

// 当前语言：任务间共享，读写都是原子操作。
Language language_get();
void language_set(Language language);
// 每次语言真正变化时加一，界面据此判断需要整页重绘文案。
uint32_t language_version();
