// 声明行情指数请求地址、Yahoo chart 响应解析和显示文本格式化的纯逻辑接口。
#pragma once

#include <stddef.h>
#include <stdint.h>

inline constexpr size_t kMarketSymbolMaxLen = 12;
inline constexpr size_t kMarketNameMaxBytes = 12;
inline constexpr size_t kMarketMaxSymbols = 8;
// 批量请求地址的缓冲区上限：8 个编码后的代码加固定前后缀。
inline constexpr size_t kMarketSparkUrlMaxLen = 512;

struct MarketQuote {
    double price = 0.0;
    double prev_close = 0.0;
    double change_pct = 0.0;
    int64_t market_time = 0;
};

enum class MarketQuoteParseResult {
    kOk,
    kBadJson,
    kNoResult,
    kBadValue,
};

// 仅允许字母、数字和 . ^ = -，长度 1..kMarketSymbolMaxLen。
bool market_symbol_valid(const char *symbol);

// 生成 Yahoo chart 请求地址，^ 会编码成 %5E。符号非法或缓冲区不足时返回 false。
bool market_quote_build_url(const char *symbol, char *out, size_t out_len);

MarketQuoteParseResult market_quote_parse_yahoo_chart(const char *response,
                                                      MarketQuote *out);

// 生成 Yahoo spark 批量请求地址：一次请求取回多个代码，只需一次 TLS 握手。
// count 必须在 1..kMarketMaxSymbols，且每个代码都合法；否则返回 false。
bool market_spark_build_url(const char *const *symbols,
                            size_t count,
                            char *out,
                            size_t out_len);

// 解析 spark 批量响应。quotes/valid 的长度都至少为 count，按请求顺序一一对应。
// 返回有效条目数；响应不是 JSON 或参数非法时返回 -1。Yahoo 会直接省略无效代码，
// 因此返回 0 表示一个都没取到（调用方应当按失败处理）。
int market_quote_parse_yahoo_spark(const char *response,
                                   const char *const *symbols,
                                   size_t count,
                                   MarketQuote *quotes,
                                   bool *valid);

// 现价文本：不带千分位，按量级保留 1 或 2 位小数（>=1000 取 1 位，否则 2 位）。
bool market_format_price(double price, char *out, size_t out_len);

// 涨跌幅文本：带正负号和两位小数，例如 "+0.04%"、"-0.88%"、"0.00%"。
bool market_format_change(double change_pct, char *out, size_t out_len);
