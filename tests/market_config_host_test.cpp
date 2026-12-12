// 验证行情指数配置的名称校验、默认值、增加规则和 blob 编解码。
#include "market_config.h"

#include <assert.h>
#include <initializer_list>
#include <string.h>

namespace {
void test_name_validation()
{
    assert(market_name_valid("上证"));
    assert(market_name_valid("DAX"));
    assert(market_name_valid("恒生指"));          // 3 个字符
    assert(!market_name_valid("恒生指数"));        // 4 个字符
    assert(!market_name_valid("FTSE"));            // 4 个字符
    assert(market_name_valid("A"));
    assert(!market_name_valid(""));
    assert(!market_name_valid(nullptr));
    assert(!market_name_valid("A\n"));             // 控制字符
    assert(!market_name_valid("\x01"));
    assert(!market_name_valid("\x7F"));
    assert(market_name_valid("日 经"));            // 含空格仍是 3 个字符
    // 非法 UTF-8。
    assert(!market_name_valid("\xC0\xAF"));        // 过长编码
    assert(!market_name_valid("\xE0\x80\x80"));    // 过长编码
    assert(!market_name_valid("\xED\xA0\x80"));    // 代理区
    assert(!market_name_valid("\xF4\x90\x80\x80"));// 超出 U+10FFFF
    assert(!market_name_valid("\xE4\xB8"));        // 截断序列
    assert(!market_name_valid("\xFF"));
    assert(!market_name_valid("\x80"));
    // 字节数超过 12：3 个 4 字节字符 = 12 字节刚好合法，再多一个字符就是 4 个字符。
    assert(market_name_valid("\xF0\x9F\x98\x80\xF0\x9F\x98\x80\xF0\x9F\x98\x80"));
}

void test_default_config()
{
    const MarketConfig d = market_config_default();
    assert(d.count == 4);
    assert(strcmp(d.entries[0].symbol, "000001.SS") == 0 && strcmp(d.entries[0].name, "上证") == 0);
    assert(strcmp(d.entries[1].symbol, "^HSI") == 0);
    assert(strcmp(d.entries[2].symbol, "^GSPC") == 0);
    assert(strcmp(d.entries[3].symbol, "^IXIC") == 0);
    assert(market_config_valid(d));
}

void test_dashboard_default()
{
    const MarketConfig d = market_config_dashboard_default();
    assert(d.count == 8 && market_config_valid(d));
    assert(strcmp(d.entries[2].name, "创业板") == 0 && strcmp(d.entries[7].symbol, "^DJI") == 0);
    uint8_t buf[kMarketConfigMaxBytes];
    assert(market_config_encode(d, buf, sizeof(buf)) > 0);
    const char *symbols[kMarketMaxSymbols];
    for (int i = 0; i < d.count; ++i) {
        symbols[i] = d.entries[i].symbol;
    }
    char url[kMarketSparkUrlMaxLen];
    assert(market_spark_build_url(symbols, d.count, url, sizeof(url)));
}

void test_add_rules()
{
    MarketConfig c;
    assert(market_config_add(&c, "^N225", "日经"));
    assert(!market_config_add(&c, "^n225", "日经2"));   // 忽略大小写的重复
    assert(!market_config_add(&c, "bad sym", "X"));
    assert(!market_config_add(&c, "^DJI", "道琼斯指"));
    assert(!market_config_add(&c, "^DJI", ""));
    assert(!market_config_add(&c, nullptr, "X"));
    assert(!market_config_add(&c, "^DJI", nullptr));
    assert(!market_config_add(nullptr, "^DJI", "X"));
    assert(c.count == 1);
    const char *syms[] = {"^A", "^B", "^C", "^D", "^E", "^F", "^G"};
    for (const char *s : syms) {
        assert(market_config_add(&c, s, "X"));
    }
    assert(c.count == 8);
    assert(!market_config_add(&c, "^H", "X"));          // 已满
    assert(c.count == 8);
    assert(market_config_valid(c));
}

void test_valid_rejects_bad_configs()
{
    MarketConfig c = market_config_default();
    c.count = 9;
    assert(!market_config_valid(c));
    c = market_config_default();
    strcpy(c.entries[1].symbol, "^gspc");  // 与第 3 项重复（忽略大小写）
    assert(!market_config_valid(c));
    c = market_config_default();
    strcpy(c.entries[0].name, "");
    assert(!market_config_valid(c));
    c = market_config_default();
    c.entries[2].symbol[0] = '\0';
    assert(!market_config_valid(c));
    MarketConfig empty;
    assert(market_config_valid(empty));
}

void test_codec_round_trip()
{
    uint8_t buf[kMarketConfigMaxBytes];
    const MarketConfig d = market_config_default();
    const size_t n = market_config_encode(d, buf, sizeof(buf));
    assert(n == kMarketConfigHeaderSize + 4 * kMarketConfigRecordSize);
    assert(buf[0] == kMarketConfigCodecVersion && buf[1] == 4);
    MarketConfig out;
    assert(market_config_decode(buf, n, &out) == MarketConfigDecodeStatus::kOk);
    assert(out.count == 4);
    for (int i = 0; i < 4; ++i) {
        assert(strcmp(out.entries[i].symbol, d.entries[i].symbol) == 0);
        assert(strcmp(out.entries[i].name, d.entries[i].name) == 0);
    }
    // 相同内容得到相同字节（便于免写判断）。
    uint8_t again[kMarketConfigMaxBytes];
    assert(market_config_encode(out, again, sizeof(again)) == n && memcmp(buf, again, n) == 0);

    // 空配置与满配置。
    MarketConfig empty;
    assert(market_config_encode(empty, buf, sizeof(buf)) == kMarketConfigHeaderSize);
    assert(market_config_decode(buf, kMarketConfigHeaderSize, &out) == MarketConfigDecodeStatus::kOk && out.count == 0);
    MarketConfig full;
    const char *syms[] = {"^A", "^B", "^C", "^D", "^E", "^F", "^G", "^H"};
    for (const char *s : syms) assert(market_config_add(&full, s, "指数"));
    assert(market_config_encode(full, buf, sizeof(buf)) == kMarketConfigMaxBytes);
    assert(market_config_decode(buf, kMarketConfigMaxBytes, &out) == MarketConfigDecodeStatus::kOk && out.count == 8);
    // 总量远小于 NVS 条目预算：满配置也不到 1/4 KB。
    assert(kMarketConfigMaxBytes <= 256);
}

void test_encode_rejects()
{
    uint8_t buf[kMarketConfigMaxBytes];
    const MarketConfig d = market_config_default();
    const size_t need = kMarketConfigHeaderSize + 4 * kMarketConfigRecordSize;
    assert(market_config_encode(d, buf, need - 1) == 0);
    assert(market_config_encode(d, buf, need) == need);
    assert(market_config_encode(d, nullptr, sizeof(buf)) == 0);
    MarketConfig bad = d;
    bad.entries[0].name[0] = '\0';
    assert(market_config_encode(bad, buf, sizeof(buf)) == 0);
}

void test_decode_rejects_corruption()
{
    uint8_t buf[kMarketConfigMaxBytes];
    const MarketConfig d = market_config_default();
    const size_t n = market_config_encode(d, buf, sizeof(buf));
    MarketConfig sentinel = market_config_default();
    sentinel.count = 1;  // 失败时必须保持不变
    MarketConfig out = sentinel;

    assert(market_config_decode(nullptr, 5, &out) == MarketConfigDecodeStatus::kEmpty);
    assert(market_config_decode(buf, 0, &out) == MarketConfigDecodeStatus::kEmpty);
    assert(market_config_decode(buf, 1, &out) == MarketConfigDecodeStatus::kBadLength);
    assert(market_config_decode(buf, n - 1, &out) == MarketConfigDecodeStatus::kBadLength);
    assert(market_config_decode(buf, n + 1, &out) == MarketConfigDecodeStatus::kBadLength);
    assert(market_config_decode(buf, n, nullptr) == MarketConfigDecodeStatus::kBadLength);

    uint8_t t[kMarketConfigMaxBytes];
    memcpy(t, buf, n);
    t[0] = 2;
    assert(market_config_decode(t, n, &out) == MarketConfigDecodeStatus::kBadVersion);
    memcpy(t, buf, n);
    t[1] = 9;
    assert(market_config_decode(t, n, &out) == MarketConfigDecodeStatus::kBadLength);
    memcpy(t, buf, n);
    t[1] = 3;  // count 与长度不符
    assert(market_config_decode(t, n, &out) == MarketConfigDecodeStatus::kBadLength);

    // 逐字节破坏每一个字节，解码后要么失败要么得到合法配置，且失败时 out 不变。
    for (size_t i = 0; i < n; ++i) {
        for (int delta : {1, 0x80, 0xFF}) {
            memcpy(t, buf, n);
            t[i] = static_cast<uint8_t>(t[i] + delta);
            out = sentinel;
            const MarketConfigDecodeStatus st = market_config_decode(t, n, &out);
            if (st == MarketConfigDecodeStatus::kOk) {
                assert(market_config_valid(out));
            } else {
                assert(out.count == 1);
            }
        }
    }
    // NUL 之后的垃圾字节必须被拒绝。
    memcpy(t, buf, n);
    t[kMarketConfigHeaderSize + 6] = 'X';  // "^HSI" 之后
    memcpy(t + 0, buf, 0);
    out = sentinel;
    // 第 0 项是 "000001.SS"(9 字符)，改第 11 字节(位于 NUL 之后)
    memcpy(t, buf, n);
    t[kMarketConfigHeaderSize + 11] = 'X';
    assert(market_config_decode(t, n, &out) == MarketConfigDecodeStatus::kBadEntry);
    // 重复代码被拒绝。
    memcpy(t, buf, n);
    memcpy(t + kMarketConfigHeaderSize + kMarketConfigRecordSize,
           t + kMarketConfigHeaderSize, kMarketSymbolMaxLen + 1);
    assert(market_config_decode(t, n, &out) == MarketConfigDecodeStatus::kBadEntry);
}
} // namespace

int main()
{
    test_name_validation();
    test_default_config();
    test_dashboard_default();
    test_add_rules();
    test_valid_rejects_bad_configs();
    test_codec_round_trip();
    test_encode_rejects();
    test_decode_rejects_corruption();
    return 0;
}
