// 实现文案表查询。表本体来自 i18n_strings.def，中日两种语言按同一顺序展开。
#include "i18n.h"

namespace {
struct Entry {
    const char *text[kLanguageCount];
};

constexpr Entry kTable[] = {
#define I18N(id, zh, ja) {{zh, ja}},
#include "i18n_strings.def"
#undef I18N
};

constexpr const char *kNames[] = {
#define I18N(id, zh, ja) #id,
#include "i18n_strings.def"
#undef I18N
};

static_assert(sizeof(kNames) / sizeof(kNames[0]) == kStrCount,
              "i18n name table size must match the Str enum");
static_assert(sizeof(kTable) / sizeof(kTable[0]) == kStrCount,
              "i18n table size must match the Str enum");
} // namespace

const char *tr(Str id, Language language)
{
    const size_t index = static_cast<size_t>(id);
    if (index >= kStrCount) {
        return "";
    }
    const uint8_t lang = static_cast<uint8_t>(language);
    return kTable[index].text[lang < kLanguageCount ? lang : 0];
}

const char *i18n_id_name(Str id)
{
    const size_t index = static_cast<size_t>(id);
    return index < kStrCount ? kNames[index] : "";
}

const char *tr(Str id)
{
    return tr(id, language_get());
}
