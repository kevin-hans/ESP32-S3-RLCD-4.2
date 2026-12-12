// 实现行情指数配置的校验、默认值和带校验的 blob 编解码。
#include "market_config.h"

#include <string.h>

namespace {
bool continuation(unsigned char c)
{
    return (c & 0xC0) == 0x80;
}

// 返回下一个 UTF-8 字符的字节数；非法序列返回 0。拒绝过长编码、代理区和超出 U+10FFFF 的码点。
size_t utf8_char_len(const unsigned char *s, size_t remaining)
{
    if (remaining == 0) {
        return 0;
    }
    const unsigned char c = s[0];
    if (c < 0x80) {
        return 1;
    }
    if (c >= 0xC2 && c <= 0xDF) {
        return (remaining >= 2 && continuation(s[1])) ? 2 : 0;
    }
    if (c >= 0xE0 && c <= 0xEF) {
        if (remaining < 3 || !continuation(s[1]) || !continuation(s[2])) {
            return 0;
        }
        if (c == 0xE0 && s[1] < 0xA0) {
            return 0;
        }
        if (c == 0xED && s[1] >= 0xA0) {
            return 0;
        }
        return 3;
    }
    if (c >= 0xF0 && c <= 0xF4) {
        if (remaining < 4 || !continuation(s[1]) || !continuation(s[2]) || !continuation(s[3])) {
            return 0;
        }
        if (c == 0xF0 && s[1] < 0x90) {
            return 0;
        }
        if (c == 0xF4 && s[1] >= 0x90) {
            return 0;
        }
        return 4;
    }
    return 0;
}

bool equal_ignore_case(const char *a, const char *b)
{
    for (; *a && *b; ++a, ++b) {
        char x = *a;
        char y = *b;
        if (x >= 'a' && x <= 'z') x = static_cast<char>(x - 'a' + 'A');
        if (y >= 'a' && y <= 'z') y = static_cast<char>(y - 'a' + 'A');
        if (x != y) {
            return false;
        }
    }
    return *a == *b;
}

bool contains_symbol(const MarketConfig &config, const char *symbol, int skip_from)
{
    for (int i = 0; i < config.count && i < skip_from; ++i) {
        if (equal_ignore_case(config.entries[i].symbol, symbol)) {
            return true;
        }
    }
    return false;
}

bool entry_valid(const MarketSymbolEntry &entry)
{
    return market_symbol_valid(entry.symbol) && market_name_valid(entry.name);
}
} // namespace

bool market_name_valid(const char *name)
{
    if (!name) {
        return false;
    }
    const size_t len = strnlen(name, kMarketNameMaxBytes + 1);
    if (len == 0 || len > kMarketNameMaxBytes) {
        return false;
    }
    const unsigned char *p = reinterpret_cast<const unsigned char *>(name);
    size_t pos = 0;
    size_t chars = 0;
    while (pos < len) {
        const size_t n = utf8_char_len(p + pos, len - pos);
        if (n == 0) {
            return false;
        }
        if (n == 1 && (p[pos] < 0x20 || p[pos] == 0x7F)) {
            return false;
        }
        pos += n;
        if (++chars > kMarketNameMaxChars) {
            return false;
        }
    }
    return true;
}

MarketConfig market_config_default()
{
    MarketConfig config;
    (void)market_config_add(&config, "000001.SS", "上证");
    (void)market_config_add(&config, "^HSI", "恒生");
    (void)market_config_add(&config, "^GSPC", "标普");
    (void)market_config_add(&config, "^IXIC", "纳指");
    return config;
}

MarketConfig market_config_dashboard_default()
{
    MarketConfig config;
    (void)market_config_add(&config, "000001.SS", "上证");
    (void)market_config_add(&config, "399001.SZ", "深证");
    (void)market_config_add(&config, "399006.SZ", "创业板");
    (void)market_config_add(&config, "^HSI", "恒生");
    (void)market_config_add(&config, "^N225", "日经");
    (void)market_config_add(&config, "^GSPC", "标普");
    (void)market_config_add(&config, "^IXIC", "纳指");
    (void)market_config_add(&config, "^DJI", "道指");
    return config;
}

bool market_config_valid(const MarketConfig &config)
{
    if (config.count > kMarketMaxSymbols) {
        return false;
    }
    for (int i = 0; i < config.count; ++i) {
        if (!entry_valid(config.entries[i])) {
            return false;
        }
        if (contains_symbol(config, config.entries[i].symbol, i)) {
            return false;
        }
    }
    return true;
}

bool market_config_add(MarketConfig *config, const char *symbol, const char *name)
{
    if (!config || config->count >= kMarketMaxSymbols) {
        return false;
    }
    if (!market_symbol_valid(symbol) || !market_name_valid(name)) {
        return false;
    }
    if (contains_symbol(*config, symbol, config->count)) {
        return false;
    }
    MarketSymbolEntry &entry = config->entries[config->count];
    entry = MarketSymbolEntry{};
    strncpy(entry.symbol, symbol, kMarketSymbolMaxLen);
    strncpy(entry.name, name, kMarketNameMaxBytes);
    ++config->count;
    return true;
}

size_t market_config_encode(const MarketConfig &config, uint8_t *out, size_t capacity)
{
    if (!out || !market_config_valid(config)) {
        return 0;
    }
    const size_t needed = kMarketConfigHeaderSize + config.count * kMarketConfigRecordSize;
    if (capacity < needed) {
        return 0;
    }
    size_t pos = 0;
    out[pos++] = kMarketConfigCodecVersion;
    out[pos++] = config.count;
    for (int i = 0; i < config.count; ++i) {
        char symbol[kMarketSymbolMaxLen + 1] = {};
        char name[kMarketNameMaxBytes + 1] = {};
        strncpy(symbol, config.entries[i].symbol, kMarketSymbolMaxLen);
        strncpy(name, config.entries[i].name, kMarketNameMaxBytes);
        memcpy(out + pos, symbol, sizeof(symbol));
        pos += sizeof(symbol);
        memcpy(out + pos, name, sizeof(name));
        pos += sizeof(name);
    }
    return pos;
}

MarketConfigDecodeStatus market_config_decode(const uint8_t *data, size_t length, MarketConfig *out)
{
    if (!out) {
        return MarketConfigDecodeStatus::kBadLength;
    }
    if (!data || length == 0) {
        return MarketConfigDecodeStatus::kEmpty;
    }
    if (length < kMarketConfigHeaderSize) {
        return MarketConfigDecodeStatus::kBadLength;
    }
    if (data[0] != kMarketConfigCodecVersion) {
        return MarketConfigDecodeStatus::kBadVersion;
    }
    const size_t count = data[1];
    if (count > kMarketMaxSymbols ||
        length != kMarketConfigHeaderSize + count * kMarketConfigRecordSize) {
        return MarketConfigDecodeStatus::kBadLength;
    }
    MarketConfig decoded;
    size_t pos = kMarketConfigHeaderSize;
    for (size_t i = 0; i < count; ++i) {
        MarketSymbolEntry entry;
        memcpy(entry.symbol, data + pos, sizeof(entry.symbol));
        pos += sizeof(entry.symbol);
        memcpy(entry.name, data + pos, sizeof(entry.name));
        pos += sizeof(entry.name);
        // 缓冲区最后一字节必须是 NUL，且 NUL 之后全为 0，保证同内容同字节。
        if (entry.symbol[kMarketSymbolMaxLen] != '\0' || entry.name[kMarketNameMaxBytes] != '\0') {
            return MarketConfigDecodeStatus::kBadEntry;
        }
        const size_t sym_len = strlen(entry.symbol);
        const size_t name_len = strlen(entry.name);
        for (size_t k = sym_len; k < sizeof(entry.symbol); ++k) {
            if (entry.symbol[k] != '\0') {
                return MarketConfigDecodeStatus::kBadEntry;
            }
        }
        for (size_t k = name_len; k < sizeof(entry.name); ++k) {
            if (entry.name[k] != '\0') {
                return MarketConfigDecodeStatus::kBadEntry;
            }
        }
        if (!market_config_add(&decoded, entry.symbol, entry.name)) {
            return MarketConfigDecodeStatus::kBadEntry;
        }
    }
    *out = decoded;
    return MarketConfigDecodeStatus::kOk;
}
