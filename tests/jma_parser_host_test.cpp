// 校验 JMA 预报/警报解析和预报区匹配：样本来自气象厅公开数据（东京都，已精简）。
#include "app_language.h"
#include "jma_offices.h"
#include "jma_parser.h"

#include <assert.h>
#include <string.h>

namespace {
// 东京都预报（精简：保留第一个预报区和一个离岛区，用来验证“取第一个区”）。
const char kForecast[] =
    "[{\"publishingOffice\":\"気象庁\",\"reportDatetime\":\"2026-12-12T11:00:00+09:00\",\"timeSeries\":["
    "{\"timeDefines\":[\"2026-12-12T11:00:00+09:00\",\"2026-12-13T00:00:00+09:00\",\"2026-12-14T00:00:00+09:00\"],"
    "\"areas\":[{\"area\":{\"name\":\"東京地方\",\"code\":\"130010\"},\"weatherCodes\":[\"201\",\"212\",\"203\"]},"
    "{\"area\":{\"name\":\"伊豆諸島北部\",\"code\":\"130020\"},\"weatherCodes\":[\"111\",\"212\",\"302\"]}]}]},"
    "{\"publishingOffice\":\"気象庁\",\"timeSeries\":["
    "{\"timeDefines\":[\"2026-12-13T00:00:00+09:00\",\"2026-12-14T00:00:00+09:00\",\"2026-12-15T00:00:00+09:00\",\"2026-12-16T00:00:00+09:00\",\"2026-12-17T00:00:00+09:00\",\"2026-12-18T00:00:00+09:00\",\"2026-12-19T00:00:00+09:00\"],"
    "\"areas\":[{\"area\":{\"name\":\"東京地方\",\"code\":\"130010\"},\"weatherCodes\":[\"212\",\"203\",\"101\",\"200\",\"202\",\"201\",\"201\"]}]}]}]";
const char kWarnings[] =
    "{\"reportDatetime\":\"2026-05-28T10:16:00+09:00\",\"areaTypes\":[{\"areas\":["
    "{\"code\":\"130010\",\"warnings\":[{\"status\":\"発表警報・注意報はなし\"}]},"
    "{\"code\":\"130020\",\"warnings\":[{\"code\":\"14\",\"status\":\"継続\"},{\"code\":\"20\",\"status\":\"継続\"}]},"
    "{\"code\":\"130030\",\"warnings\":[{\"code\":\"14\",\"status\":\"継続\"},{\"code\":\"15\",\"status\":\"継続\"},{\"code\":\"16\",\"status\":\"継続\"},{\"code\":\"20\",\"status\":\"継続\"}]},"
    "{\"code\":\"130040\",\"warnings\":[{\"code\":\"20\",\"status\":\"解除\"}]},"
    "{\"code\":\"999999\",\"warnings\":[{\"code\":\"03\",\"status\":\"発表\"},{\"code\":\"33\",\"status\":\"発表\"},{\"code\":\"14\",\"status\":\"発表\"},{\"code\":\"02\",\"status\":\"継続\"},{\"code\":\"99\",\"status\":\"発表\"}]}]}]}";

struct Parsed {
    cJSON *root;
    explicit Parsed(const char *text) : root(cJSON_Parse(text)) { assert(root); }
    ~Parsed() { cJSON_Delete(root); }
};

WeatherForecastData make_forecast()
{
    WeatherForecastData forecast;
    static const char *kDates[] = {"2026-12-12", "2026-12-13", "2026-12-14", "2026-12-15", "2026-12-16", "2026-12-17"};
    for (int i = 0; i < 6; ++i) {
        strlcpy(forecast.days[i].date, kDates[i], sizeof(forecast.days[i].date));
        strlcpy(forecast.days[i].text, "OM", sizeof(forecast.days[i].text));
        strlcpy(forecast.days[i].icon, "999", sizeof(forecast.days[i].icon));
        forecast.days[i].valid = true;
    }
    forecast.count = 6;
    forecast.ready = true;
    return forecast;
}

void test_overlay_ja()
{
    language_set(Language::kJa);
    Parsed json(kForecast);
    WeatherForecastData forecast = make_forecast();
    WeatherData weather;
    strlcpy(weather.text, "OM", sizeof(weather.text));
    char area[16];
    assert(jma_apply_forecast_overlay(json.root, &weather, &forecast, true, area, sizeof(area)) == 6);
    assert(strcmp(area, "130010") == 0); // 取第一个预报区
    assert(strcmp(forecast.days[0].text, "晴時々曇") == 0 && strcmp(forecast.days[0].icon, "101") == 0); // 201
    assert(strcmp(forecast.days[1].text, "にわか雨") == 0 && strcmp(forecast.days[1].icon, "300") == 0);   // 212
    assert(strcmp(forecast.days[2].text, "雨") == 0 && strcmp(forecast.days[2].icon, "305") == 0);          // 203
    assert(strcmp(forecast.days[3].text, "晴時々曇") == 0);                                                // 一周预报 101（日期 12-15）
    assert(strcmp(forecast.days[4].text, "曇り") == 0 && strcmp(forecast.days[4].icon, "104") == 0);       // 200
    assert(strcmp(forecast.days[5].text, "にわか雨") == 0);                                                // 202
    // 今天的天气同步到当前天气
    assert(strcmp(weather.text, "晴時々曇") == 0 && strcmp(weather.icon, "101") == 0);
    language_set(Language::kZh);
}

void test_overlay_zh_and_night()
{
    language_set(Language::kZh);
    Parsed json(kForecast);
    WeatherForecastData forecast = make_forecast();
    WeatherData weather;
    char area[16];
    assert(jma_apply_forecast_overlay(json.root, &weather, &forecast, false, area, sizeof(area)) == 6);
    assert(strcmp(forecast.days[1].text, "阵雨") == 0);
    assert(strcmp(weather.icon, "151") == 0); // 夜间：多云 101 -> 151
}

void test_overlay_partial_dates()
{
    // 预报里没有的日期保持不变；日期对不上时不覆盖。
    Parsed json(kForecast);
    WeatherForecastData forecast = make_forecast();
    strlcpy(forecast.days[0].date, "2030-01-01", sizeof(forecast.days[0].date));
    WeatherData weather;
    char area[16];
    assert(jma_apply_forecast_overlay(json.root, &weather, &forecast, true, area, sizeof(area)) == 5);
    assert(strcmp(forecast.days[0].text, "OM") == 0);
    assert(weather.text[0] == '\0'); // 今天没有被覆盖时不改当前天气
    Parsed bad("{\"x\":1}");
    assert(jma_apply_forecast_overlay(bad.root, &weather, &forecast, true, area, sizeof(area)) == 0);
    WeatherForecastData empty;
    assert(jma_apply_forecast_overlay(json.root, &weather, &empty, true, area, sizeof(area)) == 0);
}

void test_code_mapping()
{
    assert(strcmp(jma_icon_code(100), "100") == 0);
    assert(strcmp(jma_icon_code(300), "305") == 0);
    assert(strcmp(jma_icon_code(306), "307") == 0);
    assert(strcmp(jma_icon_code(400), "401") == 0);
    assert(strcmp(jma_icon_code(405), "402") == 0);
    assert(strcmp(jma_icon_code(350), "302") == 0);
    assert(strcmp(jma_icon_code(303), "404") == 0);
    assert(strcmp(jma_icon_code(999), "104") == 0); // 未知代码按曇り处理，不崩
    assert(jma_weather_text_id(100) == Str::WmoClear);
    assert(jma_weather_text_id(306) == Str::WmoHeavyRain);
    assert(jma_weather_text_id(309) == Str::WmoSleet);
}

void test_warnings()
{
    language_set(Language::kJa);
    Parsed json(kWarnings);
    WeatherAlertData alert;
    assert(jma_parse_warnings(json.root, "130010", &alert) == 0 && !alert.active);
    assert(jma_parse_warnings(json.root, "130020", &alert) == 2 && alert.active);
    assert(strcmp(alert.titles[0], "雷注意報") == 0 && strcmp(alert.titles[1], "濃霧注意報") == 0);
    assert(jma_parse_warnings(json.root, "130030", &alert) == 4);
    assert(strcmp(alert.titles[2], "波浪注意報") == 0);
    assert(jma_parse_warnings(json.root, "130040", &alert) == 0); // 解除
    // 特别警报 > 警报 > 注意报；未知代码忽略；重名只留一条
    assert(jma_parse_warnings(json.root, "999999", &alert) == 4);
    assert(strcmp(alert.titles[0], "特別警報") == 0 && alert.ranks[0] == 5);
    assert(strcmp(alert.titles[1], "大雨警報") == 0 && alert.ranks[1] == 4);
    assert(strcmp(alert.titles[2], "暴風雪警報") == 0 && alert.ranks[2] == 4);
    assert(strcmp(alert.titles[3], "雷注意報") == 0 && alert.ranks[3] == 3);
    assert(jma_parse_warnings(json.root, "000000", &alert) == 0);
    assert(jma_parse_warnings(json.root, nullptr, &alert) == 0);
    language_set(Language::kZh);
    assert(jma_parse_warnings(json.root, "130020", &alert) == 2);
    assert(strcmp(alert.titles[0], "雷注意报") == 0);
}

void test_trim()
{
    // 第二个元素（市区町村级）被丢弃，第一个元素保持可解析；字符串里的括号和转义不影响配对。
    char text[] =
        "{\"reportDatetime\":\"x\",\"areaTypes\":[{\"areas\":[{\"code\":\"130020\",\"note\":\"a]}\\\"[{\","
        "\"warnings\":[{\"code\":\"14\",\"status\":\"継続\"}]}]},{\"areas\":[{\"code\":\"1310100\"}]}],\"timeSeries\":[]}";
    assert(jma_trim_warning_json(text));
    assert(strstr(text, "1310100") == nullptr);
    Parsed json(text);
    WeatherAlertData alert;
    language_set(Language::kZh);
    assert(jma_parse_warnings(json.root, "130020", &alert) == 1);
    assert(strcmp(alert.titles[0], "雷注意报") == 0);
    // 真实结构样本也能裁剪。
    char real[sizeof(kWarnings)];
    memcpy(real, kWarnings, sizeof(kWarnings));
    assert(jma_trim_warning_json(real));
    Parsed trimmed(real);
    assert(jma_parse_warnings(trimmed.root, "130030", &alert) == 4);
    // 异常输入保持原样。
    char none[] = "{\"x\":1}";
    assert(!jma_trim_warning_json(none) && strcmp(none, "{\"x\":1}") == 0);
    char broken[] = "{\"a\":\"b\",\"areaTypes\":[{\"areas\":[";
    assert(!jma_trim_warning_json(broken));
    assert(!jma_trim_warning_json(nullptr));
}

void test_offices()
{
    double km = 0;
    const JmaOffice *tokyo = jma_nearest_office(35.6895, 139.6917, &km); // 东京都厅附近
    assert(tokyo && strcmp(tokyo->code, "130000") == 0 && km < 10);
    const JmaOffice *osaka = jma_nearest_office(34.6937, 135.5023, nullptr);
    assert(osaka && strcmp(osaka->code, "270000") == 0);
    const JmaOffice *naha = jma_nearest_office(26.2124, 127.6809, nullptr);
    assert(naha && strcmp(naha->code, "471000") == 0);
    const JmaOffice *sapporo = jma_nearest_office(43.0621, 141.3544, nullptr);
    assert(sapporo && strcmp(sapporo->code, "016000") == 0);
    // 国外：杭州、上海、首尔、纽约都不应匹配到日本。
    assert(!jma_nearest_office(30.29, 120.16, nullptr));
    assert(!jma_nearest_office(31.23, 121.47, nullptr));
    assert(!jma_nearest_office(37.57, 126.98, nullptr));
    assert(!jma_nearest_office(40.71, -74.0, nullptr));
    assert(!jma_nearest_office(200.0, 0.0, nullptr));
    // 每个坐标表项自己能匹配到自己，且代码为 6 位数字、无重复。
    for (int i = 0; i < jma_office_count(); ++i) {
        const JmaOffice *office = jma_office_at(i);
        assert(strlen(office->code) == 6);
        const JmaOffice *self = jma_nearest_office(office->lat, office->lon, nullptr);
        assert(self && strcmp(self->code, office->code) == 0);
        for (int j = i + 1; j < jma_office_count(); ++j) {
            assert(strcmp(office->code, jma_office_at(j)->code) != 0);
        }
    }
    assert(jma_office_count() == 58);
}
} // namespace

int main()
{
    test_overlay_ja();
    test_overlay_zh_and_night();
    test_overlay_partial_dates();
    test_code_mapping();
    test_warnings();
    test_trim();
    test_offices();
    return 0;
}
