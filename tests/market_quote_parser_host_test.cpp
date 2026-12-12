// 验证行情请求地址、Yahoo chart 响应解析（真实样本）和显示文本格式化。
#include "market_quote_parser.h"

#include <assert.h>
#include <math.h>
#include <string.h>

namespace {
const char *kHsi = R"JSON({"chart":{"result":[{"meta":{"currency":"HKD","symbol":"^HSI","exchangeName":"HKG","isCMEFuture":false,"fullExchangeName":"HKSE","instrumentType":"INDEX","firstTradeDate":536376600,"regularMarketTime":1796976538,"hasPrePostMarketData":false,"gmtoffset":28800,"timezone":"HKT","exchangeTimezoneName":"Asia/Hong_Kong","regularMarketPrice":22227.41,"regularMarketChangePercent":-0.879,"fulldayPrice":22227.41,"fulldayChange":-197.02,"fulldayChangePercent":-0.879,"fiftyTwoWeekHigh":28056.1,"fiftyTwoWeekLow":21892.99,"regularMarketDayHigh":22278.24,"regularMarketDayLow":21892.99,"regularMarketVolume":0,"longName":"HANG SENG INDEX","shortName":"HANG SENG INDEX","chartPreviousClose":22443.3,"priceHint":2,"currentTradingPeriod":{"pre":{"timezone":"HKT","start":1796950800,"end":1796952600,"gmtoffset":28800},"regular":{"timezone":"HKT","start":1796952600,"end":1796976600,"gmtoffset":28800},"post":{"timezone":"HKT","start":1796976600,"end":1796976600,"gmtoffset":28800}},"dataGranularity":"1d","range":"1d","validRanges":["1d","5d","1mo","3mo","6mo","1y","2y","5y","10y","ytd","max"]},"timestamp":[1796976538],"indicators":{"quote":[{"low":[21892.990234375],"close":[22227.41015625],"open":[22044.119140625],"volume":[0],"high":[22278.240234375]}],"adjclose":[{"adjclose":[22227.41015625]}]}}],"error":null}})JSON";
const char *kGspc = R"JSON({"chart":{"result":[{"meta":{"currency":"USD","symbol":"^GSPC","exchangeName":"SNP","isCMEFuture":false,"fullExchangeName":"SNP","instrumentType":"INDEX","firstTradeDate":-1325583000,"regularMarketTime":1797002012,"hasPrePostMarketData":false,"gmtoffset":-18000,"timezone":"EST","exchangeTimezoneName":"America/New_York","regularMarketPrice":7056.39,"regularMarketChangePercent":0.139,"fulldayPrice":7056.39,"fulldayChange":9.82,"fulldayChangePercent":0.139,"fiftyTwoWeekHigh":7844.52,"fiftyTwoWeekLow":6316.91,"regularMarketDayHigh":7069.94,"regularMarketDayLow":7029.13,"regularMarketVolume":472558924,"longName":"S&P 500","shortName":"S&P 500","chartPreviousClose":7046.57,"priceHint":2,"currentTradingPeriod":{"pre":{"timezone":"EST","start":1796979600,"end":1796999400,"gmtoffset":-18000},"regular":{"timezone":"EST","start":1796999400,"end":1797022800,"gmtoffset":-18000},"post":{"timezone":"EST","start":1797022800,"end":1797037200,"gmtoffset":-18000}},"dataGranularity":"1d","range":"1d","validRanges":["1d","5d","1mo","3mo","6mo","1y","2y","5y","10y","ytd","max"]},"timestamp":[1797002012],"indicators":{"quote":[{"low":[7029.1298828125],"open":[7035.72998046875],"high":[7069.93994140625],"close":[7056.39013671875],"volume":[472558924]}],"adjclose":[{"adjclose":[7056.39013671875]}]}}],"error":null}})JSON";
const char *kSpark = R"JSON({"000001.SS":{"timestamp":[1796952600],"dataGranularity":300,"end":null,"symbol":"000001.SS","fulldayChange":-23.6099,"fulldayChangePercent":-0.6464,"fulldayPrice":3629.098,"previousClose":null,"chartPreviousClose":3652.7078,"start":null,"close":[3629.098]},"^GSPC":{"timestamp":[1796999400],"dataGranularity":300,"end":null,"symbol":"^GSPC","fulldayChange":19.6,"fulldayChangePercent":0.278,"fulldayPrice":7066.17,"previousClose":null,"chartPreviousClose":7046.57,"start":null,"close":[7066.17]},"^N225":{"timestamp":[1796947200],"dataGranularity":300,"end":null,"symbol":"^N225","fulldayChange":-2249.43,"fulldayChangePercent":-3.761,"fulldayPrice":57564.61,"previousClose":null,"chartPreviousClose":59814.04,"start":null,"close":[57564.61]},"^IXIC":{"timestamp":[1796999400],"dataGranularity":300,"end":null,"symbol":"^IXIC","fulldayChange":253.621,"fulldayChangePercent":1.087,"fulldayPrice":23587.96,"previousClose":null,"chartPreviousClose":23334.34,"start":null,"close":[23587.96]},"^HSI":{"timestamp":[1796952600],"dataGranularity":300,"end":null,"symbol":"^HSI","fulldayChange":-197.02,"fulldayChangePercent":-0.879,"fulldayPrice":22227.41,"previousClose":null,"chartPreviousClose":22424.43,"start":null,"close":[22227.41]}})JSON";
const char *kSpark9 = R"JSON({"000001.SS":{"timestamp":[1796952600],"end":null,"symbol":"000001.SS","fulldayChange":-23.6099,"fulldayChangePercent":-0.6464,"fulldayPrice":3629.098,"start":null,"previousClose":null,"chartPreviousClose":3652.7078,"dataGranularity":300,"close":[3629.098]},"^GSPC":{"timestamp":[1796999400],"end":null,"symbol":"^GSPC","fulldayChange":19.6,"fulldayChangePercent":0.278,"fulldayPrice":7066.17,"start":null,"previousClose":null,"chartPreviousClose":7046.57,"dataGranularity":300,"close":[7066.17]},"^FTSE":{"timestamp":[1796976000],"end":null,"symbol":"^FTSE","fulldayChange":-86.4,"fulldayChangePercent":-0.794,"fulldayPrice":10790.92,"start":null,"previousClose":null,"chartPreviousClose":10877.32,"dataGranularity":300,"close":[10790.9]},"^N225":{"timestamp":[1796947200],"end":null,"symbol":"^N225","fulldayChange":-2249.43,"fulldayChangePercent":-3.761,"fulldayPrice":57564.61,"start":null,"previousClose":null,"chartPreviousClose":59814.04,"dataGranularity":300,"close":[57564.61]},"^IXIC":{"timestamp":[1796999400],"end":null,"symbol":"^IXIC","fulldayChange":253.621,"fulldayChangePercent":1.087,"fulldayPrice":23587.96,"start":null,"previousClose":null,"chartPreviousClose":23334.34,"dataGranularity":300,"close":[23587.96]},"^GDAXI":{"timestamp":[1796976000],"end":null,"symbol":"^GDAXI","fulldayChange":-289.451,"fulldayChangePercent":-1.13,"fulldayPrice":25315.6,"start":null,"previousClose":null,"chartPreviousClose":25605.05,"dataGranularity":300,"close":[25315.6]},"^KS11":{"timestamp":[1796947200],"end":null,"symbol":"^KS11","fulldayChange":-286.77,"fulldayChangePercent":-5.359,"fulldayPrice":5064.32,"start":null,"previousClose":null,"chartPreviousClose":5351.09,"dataGranularity":300,"close":[5064.32]},"^HSI":{"timestamp":[1796952600],"end":null,"symbol":"^HSI","fulldayChange":-197.02,"fulldayChangePercent":-0.879,"fulldayPrice":22227.41,"start":null,"previousClose":null,"chartPreviousClose":22424.43,"dataGranularity":300,"close":[22227.41]},"^DJI":{"timestamp":[1796999400],"end":null,"symbol":"^DJI","fulldayChange":-154.711,"fulldayChangePercent":-0.315,"fulldayPrice":48993.88,"start":null,"previousClose":null,"chartPreviousClose":49148.59,"dataGranularity":300,"close":[48993.88]}})JSON";
const char *kDax = R"JSON({"chart":{"result":[{"meta":{"currency":"EUR","symbol":"^GDAXI","exchangeName":"GER","isCMEFuture":false,"fullExchangeName":"XETRA","instrumentType":"INDEX","firstTradeDate":567849600,"regularMarketTime":1797001109,"hasPrePostMarketData":false,"gmtoffset":3600,"timezone":"CET","exchangeTimezoneName":"Europe/Berlin","regularMarketPrice":25143.95,"regularMarketChangePercent":-1.801,"fulldayPrice":25143.95,"fulldayChange":-461.102,"fulldayChangePercent":-1.801,"fiftyTwoWeekHigh":27001.67,"fiftyTwoWeekLow":21863.81,"regularMarketDayHigh":25263.07,"regularMarketDayLow":24890.77,"regularMarketVolume":0,"longName":"DAX P","shortName":"DAX                           P","chartPreviousClose":25605.05,"priceHint":2,"currentTradingPeriod":{"pre":{"timezone":"CET","start":1796968800,"end":1796976000,"gmtoffset":3600},"regular":{"timezone":"CET","start":1796976000,"end":1797006600,"gmtoffset":3600},"post":{"timezone":"CET","start":1797006600,"end":1797017400,"gmtoffset":3600}},"dataGranularity":"1d","range":"1d","validRanges":["1d","5d","1mo","3mo","6mo","1y","2y","5y","10y","ytd","max"]},"timestamp":[1797001109],"indicators":{"quote":[{"high":[25263.0703125],"open":[25114.2890625],"close":[25143.94921875],"volume":[0],"low":[24890.76953125]}],"adjclose":[{"adjclose":[25143.94921875]}]}}],"error":null}})JSON";

MarketQuote parse_ok(const char *json)
{
    MarketQuote q;
    assert(market_quote_parse_yahoo_chart(json, &q) == MarketQuoteParseResult::kOk);
    return q;
}

void test_real_samples()
{
    const MarketQuote hsi = parse_ok(kHsi);
    assert(fabs(hsi.price - 22227.41) < 1e-6);
    assert(fabs(hsi.prev_close - 22443.3) < 1e-6);
    assert(fabs(hsi.change_pct - (22227.41 - 22443.3) / 22443.3 * 100.0) < 1e-9);
    assert(hsi.change_pct < -0.9 && hsi.change_pct > -1.0);
    assert(hsi.market_time == 1796976538);

    const MarketQuote gspc = parse_ok(kGspc);
    assert(fabs(gspc.price - 7056.39) < 1e-6);
    assert(fabs(gspc.prev_close - 7046.57) < 1e-6);
    assert(gspc.change_pct > 0.13 && gspc.change_pct < 0.14);
    assert(gspc.market_time == 1797002012);

    const MarketQuote dax = parse_ok(kDax);
    assert(fabs(dax.price - 25143.95) < 1e-6);
    assert(fabs(dax.prev_close - 25605.05) < 1e-6);
    assert(dax.change_pct < -1.7 && dax.change_pct > -1.9);
}

void test_previous_close_fallback_and_missing_time()
{
    const MarketQuote q = parse_ok(
        R"({"chart":{"result":[{"meta":{"regularMarketPrice":110,"previousClose":100}}]}})");
    assert(fabs(q.change_pct - 10.0) < 1e-9);
    assert(q.market_time == 0);
}

void test_chart_previous_close_wins()
{
    const MarketQuote q = parse_ok(
        R"({"chart":{"result":[{"meta":{"regularMarketPrice":50,"chartPreviousClose":100,"previousClose":10}}]}})");
    assert(fabs(q.change_pct + 50.0) < 1e-9);
}

void test_rejects_bad_input()
{
    MarketQuote q;
    assert(market_quote_parse_yahoo_chart(nullptr, &q) == MarketQuoteParseResult::kBadJson);
    assert(market_quote_parse_yahoo_chart("", &q) == MarketQuoteParseResult::kBadJson);
    assert(market_quote_parse_yahoo_chart("<html>429</html>", &q) == MarketQuoteParseResult::kBadJson);
    assert(market_quote_parse_yahoo_chart("{}", &q) == MarketQuoteParseResult::kNoResult);
    assert(market_quote_parse_yahoo_chart(
               R"({"chart":{"result":null,"error":{"code":"Not Found"}}})", &q) ==
           MarketQuoteParseResult::kNoResult);
    assert(market_quote_parse_yahoo_chart(R"({"chart":{"result":[]}})", &q) ==
           MarketQuoteParseResult::kNoResult);
    assert(market_quote_parse_yahoo_chart(R"({"chart":{"result":[{}]}})", &q) ==
           MarketQuoteParseResult::kNoResult);
    assert(market_quote_parse_yahoo_chart(R"({"chart":{"result":[{"meta":{}}]}})", &q) ==
           MarketQuoteParseResult::kBadValue);
    // 字符串数字、零、负数、缺前收盘价都不能接受。
    assert(market_quote_parse_yahoo_chart(
               R"({"chart":{"result":[{"meta":{"regularMarketPrice":"7000","chartPreviousClose":7000}}]}})", &q) ==
           MarketQuoteParseResult::kBadValue);
    assert(market_quote_parse_yahoo_chart(
               R"({"chart":{"result":[{"meta":{"regularMarketPrice":0,"chartPreviousClose":7000}}]}})", &q) ==
           MarketQuoteParseResult::kBadValue);
    assert(market_quote_parse_yahoo_chart(
               R"({"chart":{"result":[{"meta":{"regularMarketPrice":-5,"chartPreviousClose":7000}}]}})", &q) ==
           MarketQuoteParseResult::kBadValue);
    assert(market_quote_parse_yahoo_chart(
               R"({"chart":{"result":[{"meta":{"regularMarketPrice":7000}}]}})", &q) ==
           MarketQuoteParseResult::kBadValue);
    assert(market_quote_parse_yahoo_chart(
               R"({"chart":{"result":[{"meta":{"regularMarketPrice":7000,"chartPreviousClose":0}}]}})", &q) ==
           MarketQuoteParseResult::kBadValue);
    assert(market_quote_parse_yahoo_chart(
               R"({"chart":{"result":[{"meta":{"regularMarketPrice":1e30,"chartPreviousClose":7000}}]}})", &q) ==
           MarketQuoteParseResult::kBadValue);
    assert(market_quote_parse_yahoo_chart(kHsi, nullptr) == MarketQuoteParseResult::kBadValue);
}

void test_failed_parse_leaves_output_untouched()
{
    MarketQuote q;
    q.price = 1.0;
    assert(market_quote_parse_yahoo_chart("{}", &q) != MarketQuoteParseResult::kOk);
    assert(q.price == 1.0);
}

void test_symbol_and_url()
{
    assert(market_symbol_valid("^HSI"));
    assert(market_symbol_valid("000001.SS"));
    assert(market_symbol_valid("GC=F"));
    assert(market_symbol_valid("BRK-B"));
    assert(!market_symbol_valid(nullptr));
    assert(!market_symbol_valid(""));
    assert(!market_symbol_valid("^HSI/../x"));
    assert(!market_symbol_valid("A B"));
    assert(!market_symbol_valid("A&b=1"));
    assert(!market_symbol_valid("^1234567890123"));  // 13 个字符
    assert(market_symbol_valid("123456789012"));      // 12 个字符

    char url[160];
    assert(market_quote_build_url("^GSPC", url, sizeof(url)));
    assert(strcmp(url,
                  "https://query1.finance.yahoo.com/v8/finance/chart/%5EGSPC?interval=1d&range=1d") == 0);
    assert(market_quote_build_url("000001.SS", url, sizeof(url)));
    assert(strstr(url, "/chart/000001.SS?") != nullptr);
    assert(!market_quote_build_url("^GSPC", url, 20));
    assert(url[0] == '\0');
    assert(!market_quote_build_url("bad symbol", url, sizeof(url)));
    assert(url[0] == '\0');
    assert(!market_quote_build_url("^GSPC", nullptr, 10));
    assert(!market_quote_build_url("^GSPC", url, 0));
    // 刚好放得下与少一个字节。
    const size_t need = strlen("https://query1.finance.yahoo.com/v8/finance/chart/%5EGSPC?interval=1d&range=1d") + 1;
    assert(market_quote_build_url("^GSPC", url, need));
    assert(!market_quote_build_url("^GSPC", url, need - 1));
}

void test_format_price()
{
    char t[16];
    assert(market_format_price(57564.61, t, sizeof(t)) && strcmp(t, "57564.6") == 0);
    assert(market_format_price(7049.56, t, sizeof(t)) && strcmp(t, "7049.6") == 0);
    assert(market_format_price(999.994, t, sizeof(t)) && strcmp(t, "999.99") == 0);
    assert(market_format_price(3629.0979, t, sizeof(t)) && strcmp(t, "3629.1") == 0);
    assert(market_format_price(0.5, t, sizeof(t)) && strcmp(t, "0.50") == 0);
    assert(!market_format_price(0.0, t, sizeof(t)) && t[0] == '\0');
    assert(!market_format_price(NAN, t, sizeof(t)));
    assert(!market_format_price(1e12, t, sizeof(t)));
    assert(!market_format_price(1234.5, t, 4) && t[0] == '\0');
    assert(!market_format_price(1234.5, nullptr, 4));
}

void test_format_change()
{
    char t[16];
    assert(market_format_change(0.0421, t, sizeof(t)) && strcmp(t, "+0.04%") == 0);
    assert(market_format_change(-0.8791, t, sizeof(t)) && strcmp(t, "-0.88%") == 0);
    assert(market_format_change(-3.76, t, sizeof(t)) && strcmp(t, "-3.76%") == 0);
    assert(market_format_change(0.0, t, sizeof(t)) && strcmp(t, "0.00%") == 0);
    assert(market_format_change(-0.004, t, sizeof(t)) && strcmp(t, "0.00%") == 0);
    assert(market_format_change(0.004, t, sizeof(t)) && strcmp(t, "0.00%") == 0);
    assert(market_format_change(12.5, t, sizeof(t)) && strcmp(t, "+12.50%") == 0);
    assert(!market_format_change(NAN, t, sizeof(t)));
    assert(!market_format_change(5000.0, t, sizeof(t)));
    assert(!market_format_change(1.0, t, 3) && t[0] == '\0');
}

void test_spark_real_sample()
{
    const char *symbols[] = {"^GSPC", "^HSI", "^N225", "^IXIC", "000001.SS", "^NOPE123"};
    MarketQuote q[6];
    bool ok[6];
    assert(market_quote_parse_yahoo_spark(kSpark, symbols, 6, q, ok) == 5);
    assert(ok[0] && ok[1] && ok[2] && ok[3] && ok[4]);
    assert(!ok[5]);  // Yahoo 直接省略无效代码
    assert(fabs(q[0].price - 7066.17) < 1e-6);
    assert(fabs(q[0].prev_close - 7046.57) < 1e-6);
    assert(fabs(q[0].change_pct - 0.278) < 0.001);          // 与 Yahoo 自带的 fulldayChangePercent 一致
    assert(q[0].market_time == 1796999400);
    assert(fabs(q[1].price - 22227.41) < 1e-6);
    assert(fabs(q[1].change_pct - (-0.879)) < 0.001);
    assert(fabs(q[2].change_pct - (-3.761)) < 0.001);
    assert(fabs(q[3].change_pct - 1.087) < 0.001);
    assert(fabs(q[4].price - 3629.098) < 1e-6);
    assert(fabs(q[4].change_pct - (-0.6464)) < 0.001);
}

void test_spark_nine_symbols_sample()
{
    const char *symbols[] = {"^GSPC", "^HSI", "^N225", "^IXIC", "^DJI", "^GDAXI", "^FTSE", "000001.SS"};
    MarketQuote q[8];
    bool ok[8];
    const int n = market_quote_parse_yahoo_spark(kSpark9, symbols, 8, q, ok);
    assert(n >= 6 && n <= 8);
    for (int i = 0; i < 8; ++i) {
        if (ok[i]) {
            assert(q[i].price > 0.0 && q[i].prev_close > 0.0 && fabs(q[i].change_pct) < 20.0);
        }
    }
}

void test_spark_fallbacks_and_nulls()
{
    const char *sym[] = {"A", "B", "C", "D"};
    MarketQuote q[4];
    bool ok[4];
    const char *json =
        R"({"A":{"close":[null,101.5,null],"chartPreviousClose":100.0,"timestamp":[1,2,3]},)"
        R"("B":{"fulldayPrice":50,"previousClose":40,"timestamp":[]},)"
        R"("C":{"fulldayPrice":"50","chartPreviousClose":40},)"
        R"("D":{"fulldayPrice":50}})";
    assert(market_quote_parse_yahoo_spark(json, sym, 4, q, ok) == 2);
    assert(ok[0] && fabs(q[0].price - 101.5) < 1e-9 && q[0].market_time == 3);
    assert(ok[1] && fabs(q[1].change_pct - 25.0) < 1e-9 && q[1].market_time == 0);
    assert(!ok[2] && !ok[3]);
}

void test_spark_rejects_bad_values()
{
    const char *sym[] = {"A", "B", "C"};
    MarketQuote q[3];
    bool ok[3];
    const char *json =
        R"({"A":{"fulldayPrice":0,"chartPreviousClose":10},)"
        R"("B":{"fulldayPrice":10,"chartPreviousClose":-1},)"
        R"("C":{"fulldayPrice":1e30,"chartPreviousClose":10}})";
    assert(market_quote_parse_yahoo_spark(json, sym, 3, q, ok) == 0);
    assert(!ok[0] && !ok[1] && !ok[2]);
}

void test_spark_error_and_bad_input()
{
    const char *sym[] = {"^X"};
    MarketQuote q[1];
    bool ok[1] = {true};
    assert(market_quote_parse_yahoo_spark(
               R"({"spark":{"result":null,"error":{"code":"Not Found"}}})", sym, 1, q, ok) == 0);
    assert(!ok[0]);
    assert(market_quote_parse_yahoo_spark("<html>429</html>", sym, 1, q, ok) == -1);
    assert(market_quote_parse_yahoo_spark("", sym, 1, q, ok) == -1);
    assert(market_quote_parse_yahoo_spark(nullptr, sym, 1, q, ok) == -1);
    assert(market_quote_parse_yahoo_spark("[1,2]", sym, 1, q, ok) == -1);
    assert(market_quote_parse_yahoo_spark("{}", nullptr, 1, q, ok) == -1);
    assert(market_quote_parse_yahoo_spark("{}", sym, 0, q, ok) == -1);
    assert(market_quote_parse_yahoo_spark("{}", sym, 9, q, ok) == -1);
    assert(market_quote_parse_yahoo_spark("{}", sym, 1, nullptr, ok) == -1);
    assert(market_quote_parse_yahoo_spark("{}", sym, 1, q, nullptr) == -1);
}

void test_spark_url()
{
    char url[kMarketSparkUrlMaxLen];
    const char *one[] = {"^GSPC"};
    assert(market_spark_build_url(one, 1, url, sizeof(url)));
    assert(strcmp(url, "https://query1.finance.yahoo.com/v8/finance/spark?symbols=%5EGSPC&range=1d&interval=1d") == 0);

    const char *three[] = {"^GSPC", "000001.SS", "GC=F"};
    assert(market_spark_build_url(three, 3, url, sizeof(url)));
    assert(strstr(url, "symbols=%5EGSPC,000001.SS,GC=F&range") != nullptr);

    // 8 个最长的代码仍然放得进推荐缓冲区。
    const char *longest[8];
    for (int i = 0; i < 8; ++i) {
        longest[i] = "^^^^^^^^^^^^";
    }
    assert(market_spark_build_url(longest, 8, url, sizeof(url)));
    assert(strlen(url) < sizeof(url));

    const char *nine[9] = {"A", "A", "A", "A", "A", "A", "A", "A", "A"};
    assert(!market_spark_build_url(nine, 9, url, sizeof(url)) && url[0] == '\0');
    assert(!market_spark_build_url(one, 0, url, sizeof(url)));
    assert(!market_spark_build_url(nullptr, 1, url, sizeof(url)));
    const char *bad[] = {"^GSPC", "bad symbol"};
    assert(!market_spark_build_url(bad, 2, url, sizeof(url)) && url[0] == '\0');
    const char *nul[] = {nullptr};
    assert(!market_spark_build_url(nul, 1, url, sizeof(url)));
    assert(!market_spark_build_url(one, 1, nullptr, 10));
    assert(!market_spark_build_url(one, 1, url, 0));

    // 精确长度边界：刚好放得下 / 少一个字节。
    assert(market_spark_build_url(one, 1, url, sizeof(url)));
    const size_t need = strlen(url) + 1;
    char tight[kMarketSparkUrlMaxLen];
    assert(market_spark_build_url(one, 1, tight, need));
    assert(!market_spark_build_url(one, 1, tight, need - 1) && tight[0] == '\0');
    for (size_t n = 1; n < 60; ++n) {
        assert(!market_spark_build_url(one, 1, tight, n));
    }
}
} // namespace

int main()
{
    test_real_samples();
    test_previous_close_fallback_and_missing_time();
    test_chart_previous_close_wins();
    test_rejects_bad_input();
    test_failed_parse_leaves_output_untouched();
    test_symbol_and_url();
    test_format_price();
    test_format_change();
    test_spark_real_sample();
    test_spark_nine_symbols_sample();
    test_spark_fallbacks_and_nulls();
    test_spark_rejects_bad_values();
    test_spark_error_and_bad_input();
    test_spark_url();
    return 0;
}
