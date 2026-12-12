// 声明行情指数配置（代码 + 显示名）的校验、默认值和 NVS blob 编解码，纯逻辑。
#pragma once

#include "market_quote_parser.h"

#include <stddef.h>
#include <stdint.h>

inline constexpr size_t kMarketNameMaxChars = 3;
inline constexpr uint8_t kMarketConfigCodecVersion = 1;
inline constexpr size_t kMarketConfigHeaderSize = 2; // version, count
inline constexpr size_t kMarketConfigRecordSize =
    (kMarketSymbolMaxLen + 1) + (kMarketNameMaxBytes + 1);
inline constexpr size_t kMarketConfigMaxBytes =
    kMarketConfigHeaderSize + kMarketMaxSymbols * kMarketConfigRecordSize;

struct MarketSymbolEntry {
    char symbol[kMarketSymbolMaxLen + 1] = {};
    char name[kMarketNameMaxBytes + 1] = {};
};

struct MarketConfig {
    uint8_t count = 0;
    MarketSymbolEntry entries[kMarketMaxSymbols] = {};
};

enum class MarketConfigDecodeStatus {
    kOk,
    kEmpty,
    kBadVersion,
    kBadLength,
    kBadEntry, // 代码或显示名非法，或代码重复
};

// 显示名：合法 UTF-8，1..kMarketNameMaxChars 个字符，不含控制字符，字节数不超过缓冲区。
bool market_name_valid(const char *name);

// 默认指数：上证、恒生、标普、纳指（共 4 个，正好一页）。
MarketConfig market_config_default();

// 看板默认指数：8 个（两页）——上证、深证、创业板、恒生、日经、标普、纳指、道指。
MarketConfig market_config_dashboard_default();

// 整份配置合法：数量在 0..上限，每项代码和显示名合法，代码不重复（忽略大小写）。
bool market_config_valid(const MarketConfig &config);

// 向配置里追加一项。非法、重复或已满时返回 false，配置不变。
bool market_config_add(MarketConfig *config, const char *symbol, const char *name);

// 返回写入的字节数；缓冲不足或配置非法时返回 0。
size_t market_config_encode(const MarketConfig &config, uint8_t *out, size_t capacity);
// 成功时 out 被完整替换；失败时 out 不变。
MarketConfigDecodeStatus market_config_decode(const uint8_t *data, size_t length, MarketConfig *out);
