// 声明按指数代码推断所属市场和当前交易时段（盘前/盘中/午休/盘后/休市）的纯逻辑。
#pragma once

#include <stdint.h>
#include <time.h>

enum class MarketRegion : uint8_t { kUnknown, kChina, kHongKong, kJapan, kUS };

enum class MarketSession : uint8_t {
    kUnknown, // 无法判断（未知市场或没有行情时间）
    kPre,     // 盘前
    kOpen,    // 盘中
    kLunch,   // 午休
    kPost,    // 盘后
    kClosed,  // 休市（周末、节假日或夜间）
};

// 按代码判断市场：.SS/.SZ 为 A 股，^HSI 为港股，^N225 为日股，^GSPC/^IXIC/^DJI 为美股。
MarketRegion market_region_for_symbol(const char *symbol);

// now 与 last_quote_time 都是 UTC 秒。last_quote_time 用来识别节假日：
// 本地已过开盘时间，但最新行情仍不是今天的，说明今天没开市。
MarketSession market_session_at(MarketRegion region, time_t now, time_t last_quote_time);
