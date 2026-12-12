// 实现界面语言的原子状态；仅在语言真的变化时递增版本号。
#include "app_language.h"

#include <atomic>

namespace {
std::atomic<uint8_t> s_language{static_cast<uint8_t>(Language::kZh)};
std::atomic<uint32_t> s_language_version{0};
} // namespace

Language language_get()
{
    return language_from_stored(s_language.load(std::memory_order_acquire));
}

void language_set(Language language)
{
    const uint8_t next = static_cast<uint8_t>(language);
    const uint8_t previous = s_language.exchange(next, std::memory_order_acq_rel);
    if (previous != next) {
        s_language_version.fetch_add(1U, std::memory_order_release);
    }
}

uint32_t language_version()
{
    return s_language_version.load(std::memory_order_acquire);
}
