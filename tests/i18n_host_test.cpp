// 验证文案表的完整性、中日占位符一致性，以及语言状态的切换和版本号规则。
#include "app_language.h"
#include "i18n.h"

#include <assert.h>
#include <string.h>

namespace {
// 取出字符串里按顺序出现的 printf 转换符（忽略 %%），拼成一个简短签名，如 "sd"。
size_t conversion_signature(const char *text, char *out, size_t cap)
{
    size_t n = 0;
    for (const char *p = text; *p; ++p) {
        if (*p != '%') {
            continue;
        }
        ++p;
        if (*p == '%') {
            continue;
        }
        while (*p && strchr("-+ #0123456789.lhz", *p)) {
            ++p;
        }
        if (*p == '\0') {
            break; // 末尾单独的 %（如占位文本 "湿度 --%"）按普通字符处理
        }
        assert(n + 1 < cap);
        out[n++] = *p;
    }
    out[n] = '\0';
    return n;
}

void test_every_entry_has_both_languages()
{
    for (size_t i = 0; i < kStrCount; ++i) {
        const Str id = static_cast<Str>(i);
        const char *zh = tr(id, Language::kZh);
        const char *ja = tr(id, Language::kJa);
        assert(zh && zh[0] != '\0');
        assert(ja && ja[0] != '\0');
        // 界面小标签不超过 96 字节；配网页的说明文字允许更长，但仍要有上限。
        const size_t limit = strncmp(i18n_id_name(id), "Portal", 6) == 0 ? 320 : 96;
        assert(strlen(zh) < limit && strlen(ja) < limit);
    }
}

void test_placeholders_match_between_languages()
{
    for (size_t i = 0; i < kStrCount; ++i) {
        const Str id = static_cast<Str>(i);
        char zh_sig[16];
        char ja_sig[16];
        conversion_signature(tr(id, Language::kZh), zh_sig, sizeof(zh_sig));
        conversion_signature(tr(id, Language::kJa), ja_sig, sizeof(ja_sig));
        assert(strcmp(zh_sig, ja_sig) == 0);
    }
}

// 设置页底部反馈行和 OTA 提示行的缓冲区都是 48 字节（含结尾 0）：Fb、OtaHint 开头的文案两种语言都必须放得下。
void test_feedback_strings_fit_the_feedback_buffer()
{
    constexpr size_t kFeedbackBytes = 48;
    size_t checked = 0;
    for (size_t i = 0; i < kStrCount; ++i) {
        const Str id = static_cast<Str>(i);
        const char *name = i18n_id_name(id);
        if (strncmp(name, "Fb", 2) != 0 && strncmp(name, "OtaHint", 7) != 0) {
            continue;
        }
        ++checked;
        assert(strlen(tr(id, Language::kZh)) < kFeedbackBytes);
        assert(strlen(tr(id, Language::kJa)) < kFeedbackBytes);
    }
    assert(checked > 0);
    assert(strcmp(i18n_id_name(Str::kCount), "") == 0);
}

void test_known_entries()
{
    assert(strcmp(tr(Str::SettingsSyncTime, Language::kZh), "同步时间") == 0);
    assert(strcmp(tr(Str::SettingsSyncTime, Language::kJa), "時刻を同期") == 0);
    assert(strcmp(tr(Str::SettingsVolumeFmt, Language::kJa), "音量 %d%%") == 0);
}

void test_out_of_range_is_safe()
{
    assert(strcmp(tr(Str::kCount, Language::kZh), "") == 0);
    assert(strcmp(tr(static_cast<Str>(60000), Language::kJa), "") == 0);
    // 非法语言值回落到中文，而不是越界读表。
    assert(strcmp(tr(Str::SettingsSyncTime, static_cast<Language>(77)), "同步时间") == 0);
}

void test_language_helpers()
{
    assert(language_from_stored(0) == Language::kZh);
    assert(language_from_stored(1) == Language::kJa);
    assert(language_from_stored(2) == Language::kZh);
    assert(language_from_stored(255) == Language::kZh);
    assert(language_stored_valid(0) && language_stored_valid(1));
    assert(!language_stored_valid(2) && !language_stored_valid(255));
    assert(language_next(Language::kZh) == Language::kJa);
    assert(language_next(Language::kJa) == Language::kZh);
}

void test_api_code_round_trip()
{
    for (uint8_t i = 0; i < kLanguageCount; ++i) {
        const Language lang = static_cast<Language>(i);
        Language parsed = Language::kZh;
        assert(language_from_api_code(language_api_code(lang), &parsed));
        assert(parsed == lang);
    }
    Language untouched = Language::kJa;
    assert(!language_from_api_code("", &untouched) && untouched == Language::kJa);
    assert(!language_from_api_code("en", &untouched) && untouched == Language::kJa);
    assert(!language_from_api_code("JA", &untouched) && untouched == Language::kJa);
    assert(!language_from_api_code("ja ", &untouched) && untouched == Language::kJa);
    assert(!language_from_api_code(nullptr, &untouched));
    assert(!language_from_api_code("zh", nullptr));
}

// 配网页文案会被放进 HTML 属性和 JS 单引号字符串，不能含单引号、反斜杠和尖括号。
void test_portal_strings_are_html_safe()
{
    size_t checked = 0;
    for (size_t i = 0; i < kStrCount; ++i) {
        const Str id = static_cast<Str>(i);
        if (strncmp(i18n_id_name(id), "Portal", 6) != 0) {
            continue;
        }
        ++checked;
        for (uint8_t l = 0; l < kLanguageCount; ++l) {
            const char *text = tr(id, static_cast<Language>(l));
            assert(strpbrk(text, "'\\<>\"") == nullptr);
        }
    }
    assert(checked > 50);
}

void test_language_state_and_version()
{
    assert(language_get() == Language::kZh);  // 出厂默认
    const uint32_t v0 = language_version();
    language_set(Language::kZh);              // 没变化不应递增版本
    assert(language_version() == v0);
    language_set(Language::kJa);
    assert(language_get() == Language::kJa);
    assert(language_version() == v0 + 1);
    assert(strcmp(tr(Str::SettingsSyncTime), "時刻を同期") == 0);   // 无参版本跟随当前语言
    language_set(Language::kJa);
    assert(language_version() == v0 + 1);
    language_set(Language::kZh);
    assert(language_version() == v0 + 2);
    assert(strcmp(tr(Str::SettingsSyncTime), "同步时间") == 0);
}
} // namespace

int main()
{
    test_every_entry_has_both_languages();
    test_placeholders_match_between_languages();
    test_feedback_strings_fit_the_feedback_buffer();
    test_known_entries();
    test_out_of_range_is_safe();
    test_language_helpers();
    test_api_code_round_trip();
    test_portal_strings_are_html_safe();
    test_language_state_and_version();
    return 0;
}
