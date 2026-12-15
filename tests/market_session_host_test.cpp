// 验证按代码识别市场，以及各市场盘前/盘中/午休/盘后/休市和美股夏令时的判断。
#include "market_session.h"

#include <assert.h>

namespace {
void test_region_mapping()
{
    assert(market_region_for_symbol("000001.SS") == MarketRegion::kChina);
    assert(market_region_for_symbol("399006.SZ") == MarketRegion::kChina);
    assert(market_region_for_symbol("^HSI") == MarketRegion::kHongKong);
    assert(market_region_for_symbol("^N225") == MarketRegion::kJapan);
    assert(market_region_for_symbol("^GSPC") == MarketRegion::kUS);
    assert(market_region_for_symbol("^IXIC") == MarketRegion::kUS);
    assert(market_region_for_symbol("^DJI") == MarketRegion::kUS);
    assert(market_region_for_symbol("AAPL") == MarketRegion::kUnknown);
    assert(market_region_for_symbol("") == MarketRegion::kUnknown);
    assert(market_region_for_symbol(nullptr) == MarketRegion::kUnknown);
}

void test_china_day()
{
    const time_t quote = 1797300000; // 当天
    assert(market_session_at(MarketRegion::kChina, 1797300000, quote) == MarketSession::kOpen);  // 10:00
    assert(market_session_at(MarketRegion::kChina, 1797307200, quote) == MarketSession::kLunch); // 12:00
    assert(market_session_at(MarketRegion::kChina, 1797321600, quote) == MarketSession::kPost);  // 16:00
    assert(market_session_at(MarketRegion::kChina, 1797645600, quote) == MarketSession::kClosed); // 周六
}

void test_holiday_detected_by_stale_quote()
{
    // 周二 10:00 已过开盘，但最新行情是前一天的：当天没开市。
    assert(market_session_at(MarketRegion::kChina, 1797300000, 1797213600) == MarketSession::kClosed);
}

void test_asia_pre_open()
{
    assert(market_session_at(MarketRegion::kHongKong, 1797297000, 1797213600) == MarketSession::kPre); // 09:10
    assert(market_session_at(MarketRegion::kJapan, 1797296400, 1797296400) == MarketSession::kOpen);   // 10:00
}

void test_us_with_daylight_saving()
{
    assert(market_session_at(MarketRegion::kUS, 1784116800, 1784116800) == MarketSession::kPre);  // 夏令 08:00
    assert(market_session_at(MarketRegion::kUS, 1784124000, 1784124000) == MarketSession::kOpen); // 夏令 10:00
    assert(market_session_at(MarketRegion::kUS, 1784149200, 1784124000) == MarketSession::kPost); // 夏令 17:00
    assert(market_session_at(MarketRegion::kUS, 1797343200, 1797343200) == MarketSession::kPre);  // 冬令 09:00
    assert(market_session_at(MarketRegion::kUS, 1797346800, 1797346800) == MarketSession::kOpen); // 冬令 10:00
    assert(market_session_at(MarketRegion::kUS, 1797303600, 1797213600) == MarketSession::kClosed); // 冬令 22:00
}

void test_unknown_inputs()
{
    assert(market_session_at(MarketRegion::kUnknown, 1797300000, 0) == MarketSession::kUnknown);
    assert(market_session_at(MarketRegion::kChina, 0, 0) == MarketSession::kUnknown);
}
} // namespace

int main()
{
    test_region_mapping();
    test_china_day();
    test_holiday_detected_by_stale_quote();
    test_asia_pre_open();
    test_us_with_daylight_saving();
    test_unknown_inputs();
    return 0;
}
