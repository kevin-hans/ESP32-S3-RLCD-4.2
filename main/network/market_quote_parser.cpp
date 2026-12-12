// 实现行情指数请求地址、Yahoo chart 响应解析和显示文本格式化，不包含 HTTP 或缓存。
#include "market_quote_parser.h"

#include "network_json_root.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace {
constexpr double kMaxSaneValue = 1.0e9;
constexpr const char *kChartUrlPrefix =
    "https://query1.finance.yahoo.com/v8/finance/chart/";
constexpr const char *kChartUrlSuffix = "?interval=1d&range=1d";

bool symbol_char_allowed(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
           (c >= 'a' && c <= 'z') || c == '.' || c == '^' || c == '=' ||
           c == '-';
}

bool sane_positive(double value)
{
    return isfinite(value) && value > 0.0 && value < kMaxSaneValue;
}

bool read_number(const cJSON *meta, const char *name, double *out)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(meta, name);
    if (!cJSON_IsNumber(item)) {
        return false;
    }
    *out = item->valuedouble;
    return true;
}

bool last_number_in_array(const cJSON *array, double *out)
{
    if (!cJSON_IsArray(array)) {
        return false;
    }
    for (int i = cJSON_GetArraySize(array) - 1; i >= 0; --i) {
        const cJSON *item = cJSON_GetArrayItem(array, i);
        if (cJSON_IsNumber(item)) {
            *out = item->valuedouble;
            return true;
        }
    }
    return false;
}

size_t append_encoded_symbol(const char *symbol, char *out, size_t out_len, size_t used)
{
    for (const char *p = symbol; *p; ++p) {
        const bool caret = (*p == '^');
        const size_t need = caret ? 3 : 1;
        if (used + need >= out_len) {
            return out_len;
        }
        if (caret) {
            memcpy(out + used, "%5E", 3);
        } else {
            out[used] = *p;
        }
        used += need;
    }
    return used;
}
} // namespace

bool market_symbol_valid(const char *symbol)
{
    if (!symbol) {
        return false;
    }
    const size_t len = strlen(symbol);
    if (len == 0 || len > kMarketSymbolMaxLen) {
        return false;
    }
    for (size_t i = 0; i < len; ++i) {
        if (!symbol_char_allowed(symbol[i])) {
            return false;
        }
    }
    return true;
}

bool market_quote_build_url(const char *symbol, char *out, size_t out_len)
{
    if (!out || out_len == 0) {
        return false;
    }
    out[0] = '\0';
    if (!market_symbol_valid(symbol)) {
        return false;
    }
    char encoded[kMarketSymbolMaxLen * 3 + 1] = {};
    size_t used = 0;
    for (const char *p = symbol; *p; ++p) {
        if (*p == '^') {
            memcpy(encoded + used, "%5E", 3);
            used += 3;
        } else {
            encoded[used++] = *p;
        }
    }
    const int written = snprintf(out, out_len, "%s%s%s",
                                 kChartUrlPrefix, encoded, kChartUrlSuffix);
    if (written < 0 || static_cast<size_t>(written) >= out_len) {
        out[0] = '\0';
        return false;
    }
    return true;
}

MarketQuoteParseResult market_quote_parse_yahoo_chart(const char *response,
                                                      MarketQuote *out)
{
    if (!out) {
        return MarketQuoteParseResult::kBadValue;
    }
    NetworkJsonRoot root(response);
    if (!root) {
        return MarketQuoteParseResult::kBadJson;
    }
    const cJSON *chart = cJSON_GetObjectItemCaseSensitive(root.get(), "chart");
    const cJSON *results = chart ? cJSON_GetObjectItemCaseSensitive(chart, "result") : nullptr;
    if (!cJSON_IsArray(results) || cJSON_GetArraySize(results) < 1) {
        return MarketQuoteParseResult::kNoResult;
    }
    const cJSON *first = cJSON_GetArrayItem(results, 0);
    const cJSON *meta = first ? cJSON_GetObjectItemCaseSensitive(first, "meta") : nullptr;
    if (!cJSON_IsObject(meta)) {
        return MarketQuoteParseResult::kNoResult;
    }
    double price = 0.0;
    double prev = 0.0;
    if (!read_number(meta, "regularMarketPrice", &price)) {
        return MarketQuoteParseResult::kBadValue;
    }
    if (!read_number(meta, "chartPreviousClose", &prev) &&
        !read_number(meta, "previousClose", &prev)) {
        return MarketQuoteParseResult::kBadValue;
    }
    if (!sane_positive(price) || !sane_positive(prev)) {
        return MarketQuoteParseResult::kBadValue;
    }
    double when = 0.0;
    read_number(meta, "regularMarketTime", &when);
    MarketQuote quote;
    quote.price = price;
    quote.prev_close = prev;
    quote.change_pct = (price - prev) / prev * 100.0;
    quote.market_time = (isfinite(when) && when > 0.0 && when < kMaxSaneValue * 10.0)
                            ? static_cast<int64_t>(when)
                            : 0;
    *out = quote;
    return MarketQuoteParseResult::kOk;
}

bool market_format_price(double price, char *out, size_t out_len)
{
    if (!out || out_len == 0) {
        return false;
    }
    out[0] = '\0';
    if (!sane_positive(price)) {
        return false;
    }
    const int written = snprintf(out, out_len, price >= 1000.0 ? "%.1f" : "%.2f", price);
    if (written < 0 || static_cast<size_t>(written) >= out_len) {
        out[0] = '\0';
        return false;
    }
    return true;
}

bool market_format_change(double change_pct, char *out, size_t out_len)
{
    if (!out || out_len == 0) {
        return false;
    }
    out[0] = '\0';
    if (!isfinite(change_pct) || fabs(change_pct) >= 1000.0) {
        return false;
    }
    // 先按两位小数取整，避免 -0.004 显示成 "-0.00%"。
    const double rounded = round(change_pct * 100.0) / 100.0;
    const char *sign = rounded > 0.0 ? "+" : "";
    const int written = snprintf(out, out_len, "%s%.2f%%", sign, rounded == 0.0 ? 0.0 : rounded);
    if (written < 0 || static_cast<size_t>(written) >= out_len) {
        out[0] = '\0';
        return false;
    }
    return true;
}

bool market_spark_build_url(const char *const *symbols,
                            size_t count,
                            char *out,
                            size_t out_len)
{
    if (!out || out_len == 0) {
        return false;
    }
    out[0] = '\0';
    if (!symbols || count == 0 || count > kMarketMaxSymbols) {
        return false;
    }
    for (size_t i = 0; i < count; ++i) {
        if (!market_symbol_valid(symbols[i])) {
            return false;
        }
    }
    static const char kPrefix[] = "https://query1.finance.yahoo.com/v8/finance/spark?symbols=";
    static const char kSuffix[] = "&range=1d&interval=1d";
    size_t used = sizeof(kPrefix) - 1;
    if (used >= out_len) {
        return false;
    }
    memcpy(out, kPrefix, used);
    for (size_t i = 0; i < count; ++i) {
        if (i > 0) {
            if (used + 1 >= out_len) {
                out[0] = '\0';
                return false;
            }
            out[used++] = ',';
        }
        used = append_encoded_symbol(symbols[i], out, out_len, used);
        if (used >= out_len) {
            out[0] = '\0';
            return false;
        }
    }
    if (used + sizeof(kSuffix) > out_len) {
        out[0] = '\0';
        return false;
    }
    memcpy(out + used, kSuffix, sizeof(kSuffix));
    return true;
}

int market_quote_parse_yahoo_spark(const char *response,
                                   const char *const *symbols,
                                   size_t count,
                                   MarketQuote *quotes,
                                   bool *valid)
{
    if (!symbols || !quotes || !valid || count == 0 || count > kMarketMaxSymbols) {
        return -1;
    }
    for (size_t i = 0; i < count; ++i) {
        valid[i] = false;
    }
    NetworkJsonRoot root(response);
    if (!root || !cJSON_IsObject(root.get())) {
        return -1;
    }
    int ok = 0;
    for (size_t i = 0; i < count; ++i) {
        if (!symbols[i]) {
            continue;
        }
        const cJSON *entry = cJSON_GetObjectItemCaseSensitive(root.get(), symbols[i]);
        if (!cJSON_IsObject(entry)) {
            continue;
        }
        double price = 0.0;
        double prev = 0.0;
        if (!read_number(entry, "fulldayPrice", &price) &&
            !last_number_in_array(cJSON_GetObjectItemCaseSensitive(entry, "close"), &price)) {
            continue;
        }
        if (!read_number(entry, "chartPreviousClose", &prev) &&
            !read_number(entry, "previousClose", &prev)) {
            continue;
        }
        if (!sane_positive(price) || !sane_positive(prev)) {
            continue;
        }
        double when = 0.0;
        last_number_in_array(cJSON_GetObjectItemCaseSensitive(entry, "timestamp"), &when);
        MarketQuote quote;
        quote.price = price;
        quote.prev_close = prev;
        quote.change_pct = (price - prev) / prev * 100.0;
        quote.market_time = (isfinite(when) && when > 0.0 && when < kMaxSaneValue * 10.0)
                                ? static_cast<int64_t>(when)
                                : 0;
        quotes[i] = quote;
        valid[i] = true;
        ++ok;
    }
    return ok;
}
