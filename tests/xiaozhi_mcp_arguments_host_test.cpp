// 验证小智 MCP 工具参数的类型、范围、默认值和文本边界。
#include "xiaozhi_json_owner.h"
#include "xiaozhi_mcp_arguments.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {
void expect(bool condition, const char *message)
{
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

void parse(XiaozhiJsonOwner *root, const char *json)
{
    expect(root != nullptr, "test JSON owner missing");
    root->reset(cJSON_Parse(json));
    expect(static_cast<bool>(*root), "test JSON did not parse");
}

void test_volume()
{
    int volume = -1;
    XiaozhiJsonOwner root;
    parse(&root, "{\"volume\":0}");
    expect(xiaozhi_mcp_arguments::parse_volume(root.get(), &volume) && volume == 0,
           "minimum volume rejected");
    parse(&root, "{\"volume\":100}");
    expect(xiaozhi_mcp_arguments::parse_volume(root.get(), &volume) && volume == 100,
           "maximum volume rejected");
    parse(&root, "{\"volume\":50.5}");
    expect(!xiaozhi_mcp_arguments::parse_volume(root.get(), &volume),
           "fractional volume accepted");
    parse(&root, "{\"volume\":101}");
    expect(!xiaozhi_mcp_arguments::parse_volume(root.get(), &volume),
           "out-of-range volume accepted");
    expect(!xiaozhi_mcp_arguments::parse_volume(root.get(), nullptr),
           "null volume output accepted");
}

void test_alarm()
{
    XiaozhiMcpAlarmRequest request = {};
    XiaozhiJsonOwner root;
    parse(&root, "{\"hour\":0,\"minute\":59,\"label\":\"wake\"}");
    expect(xiaozhi_mcp_arguments::parse_alarm(root.get(), &request), "valid alarm rejected");
    expect(request.hour == 0 && request.minute == 59 && request.repeat_mask == 0 &&
               std::strcmp(request.label, "wake") == 0,
           "alarm fields mismatch");
    parse(&root, "{\"hour\":24,\"minute\":0}");
    expect(!xiaozhi_mcp_arguments::parse_alarm(root.get(), &request),
           "invalid alarm hour accepted");
    // 旧的 confirm_replace 参数不再有意义，模型仍可能带上，应被忽略而不是报错。
    parse(&root, "{\"hour\":7,\"minute\":30,\"confirm_replace\":true}");
    expect(xiaozhi_mcp_arguments::parse_alarm(root.get(), &request) && request.repeat_mask == 0,
           "legacy confirm_replace was not ignored");

    // 预设重复规则。掩码 bit0=周日，与 tm_wday 一致。
    struct {
        const char *json;
        uint8_t mask;
    } presets[] = {
        {"{\"hour\":7,\"minute\":0,\"repeat\":\"once\"}", 0},
        {"{\"hour\":7,\"minute\":0,\"repeat\":\"daily\"}", 0x7F},
        {"{\"hour\":7,\"minute\":0,\"repeat\":\"weekdays\"}", 0x3E},
        {"{\"hour\":7,\"minute\":0,\"repeat\":\"weekends\"}", 0x41},
        // 周一(1)、周三(3)、周五(5) -> bit1/3/5
        {"{\"hour\":7,\"minute\":0,\"repeat\":\"custom\",\"days\":[1,3,5]}", 0x2A},
        // 只给 days 视为 custom；7 是周日 -> bit0；重复项无害
        {"{\"hour\":7,\"minute\":0,\"days\":[7,7,6]}", 0x41},
    };
    for (const auto &preset : presets) {
        parse(&root, preset.json);
        request = {};
        expect(xiaozhi_mcp_arguments::parse_alarm(root.get(), &request) &&
                   request.repeat_mask == preset.mask,
               preset.json);
    }
    const char *rejected[] = {
        "{\"hour\":7,\"minute\":0,\"repeat\":\"hourly\"}",                    // 未知规则
        "{\"hour\":7,\"minute\":0,\"repeat\":5}",                               // 非字符串
        "{\"hour\":7,\"minute\":0,\"repeat\":\"custom\"}",                     // custom 缺 days
        "{\"hour\":7,\"minute\":0,\"repeat\":\"custom\",\"days\":[]}",        // 空 days
        "{\"hour\":7,\"minute\":0,\"repeat\":\"daily\",\"days\":[1]}",        // 预设与 days 冲突
        "{\"hour\":7,\"minute\":0,\"days\":[0]}",                               // 0 不是星期
        "{\"hour\":7,\"minute\":0,\"days\":[8]}",                               // 8 越界
        "{\"hour\":7,\"minute\":0,\"days\":[1.5]}",                             // 非整数
        "{\"hour\":7,\"minute\":0,\"days\":[\"mon\"]}",                         // 非数字
        "{\"hour\":7,\"minute\":0,\"days\":1}",                                 // 非数组
        "{\"hour\":7,\"minute\":0,\"days\":[1,2,3,4,5,6,7,1,2,3,4,5,6,7,1]}",   // 过长
    };
    for (const char *json : rejected) {
        parse(&root, json);
        expect(!xiaozhi_mcp_arguments::parse_alarm(root.get(), &request), json);
    }

    const std::string long_label(80, 'L');
    const std::string json = "{\"hour\":7,\"minute\":30,\"label\":\"" + long_label + "\"}";
    parse(&root, json.c_str());
    expect(xiaozhi_mcp_arguments::parse_alarm(root.get(), &request),
           "long alarm label rejected");
    expect(std::strlen(request.label) == sizeof(request.label) - 1,
           "alarm label truncation changed");
}

void test_target()
{
    XiaozhiMcpTargetRequest request = {};
    XiaozhiJsonOwner root;
    parse(&root, "{\"id\":3}");
    expect(xiaozhi_mcp_arguments::parse_target(root.get(), &request) && !request.all &&
               request.id == 3,
           "id target rejected");
    parse(&root, "{\"all\":true}");
    expect(xiaozhi_mcp_arguments::parse_target(root.get(), &request) && request.all,
           "all target rejected");
    const char *rejected[] = {
        "{}",                       // 都没给
        "{\"all\":false}",          // all=false 等于没给
        "{\"id\":3,\"all\":true}",  // 两个都给
        "{\"id\":0}",              // id 范围 1..255
        "{\"id\":256}",
        "{\"id\":1.5}",
        "{\"id\":\"3\"}",
        "{\"all\":1}",              // 必须是布尔
    };
    for (const char *json : rejected) {
        parse(&root, json);
        expect(!xiaozhi_mcp_arguments::parse_target(root.get(), &request), json);
    }
    // id=3 且 all=false 是明确的单个目标。
    parse(&root, "{\"id\":3,\"all\":false}");
    expect(xiaozhi_mcp_arguments::parse_target(root.get(), &request) && !request.all &&
               request.id == 3,
           "id with all=false rejected");
}

void test_countdown()
{
    XiaozhiMcpCountdownRequest request = {};
    XiaozhiJsonOwner root;
    parse(&root, "{\"duration_seconds\":1,\"label\":\"tea\"}");
    expect(xiaozhi_mcp_arguments::parse_countdown(root.get(), &request),
           "minimum countdown rejected");
    expect(request.duration_seconds == 1 && std::strcmp(request.label, "tea") == 0,
           "countdown fields mismatch");
    parse(&root, "{\"duration_seconds\":604800}");
    expect(xiaozhi_mcp_arguments::parse_countdown(root.get(), &request) &&
               request.duration_seconds == 604800,
           "maximum countdown rejected");
    parse(&root, "{\"duration_seconds\":0}");
    expect(!xiaozhi_mcp_arguments::parse_countdown(root.get(), &request),
           "zero countdown accepted");
    parse(&root, "{\"duration_seconds\":1.5}");
    expect(!xiaozhi_mcp_arguments::parse_countdown(root.get(), &request),
           "fractional countdown accepted");
}

void test_pomodoro()
{
    XiaozhiMcpPomodoroRequest request = {};
    XiaozhiJsonOwner root;
    parse(&root, "{\"action\":\"start\"}");
    expect(xiaozhi_mcp_arguments::parse_pomodoro(root.get(), &request),
           "default pomodoro rejected");
    expect(request.action == kXiaozhiMcpPomodoroStart && !request.has_duration_seconds &&
               request.duration_seconds == 1500,
           "default pomodoro fields mismatch");
    parse(&root, "{\"action\":\"start\",\"duration_seconds\":5999}");
    expect(xiaozhi_mcp_arguments::parse_pomodoro(root.get(), &request) &&
               request.has_duration_seconds && request.duration_seconds == 5999,
           "maximum pomodoro rejected");
    parse(&root, "{\"action\":\"cancel\"}");
    expect(xiaozhi_mcp_arguments::parse_pomodoro(root.get(), &request) &&
               request.action == kXiaozhiMcpPomodoroCancel,
           "pomodoro cancel rejected");
    parse(&root, "{\"action\":\"status\"}");
    expect(xiaozhi_mcp_arguments::parse_pomodoro(root.get(), &request) &&
               request.action == kXiaozhiMcpPomodoroStatus,
           "pomodoro status rejected");
    parse(&root, "{\"action\":\"cancel\",\"duration_seconds\":1}");
    expect(!xiaozhi_mcp_arguments::parse_pomodoro(root.get(), &request),
           "cancel duration accepted");
    parse(&root, "{\"action\":\"start\",\"duration_seconds\":1.5}");
    expect(!xiaozhi_mcp_arguments::parse_pomodoro(root.get(), &request),
           "fractional pomodoro accepted");
    parse(&root, "{\"action\":\"pause\"}");
    expect(!xiaozhi_mcp_arguments::parse_pomodoro(root.get(), &request),
           "unknown pomodoro action accepted");
}

void test_weather_city()
{
    XiaozhiMcpWeatherCityRequest request = {};
    XiaozhiJsonOwner root;
    parse(&root, "{\"city\":\"杭州市\"}");
    expect(xiaozhi_mcp_arguments::parse_weather_city(root.get(), &request) &&
               std::strcmp(request.city, "杭州市") == 0,
           "valid weather city rejected");
    parse(&root, "{\"city\":\"\"}");
    expect(!xiaozhi_mcp_arguments::parse_weather_city(root.get(), &request),
           "empty weather city accepted");
    const std::string maximum_city(63, 'C');
    const std::string maximum_json = "{\"city\":\"" + maximum_city + "\"}";
    parse(&root, maximum_json.c_str());
    expect(xiaozhi_mcp_arguments::parse_weather_city(root.get(), &request) &&
               std::strlen(request.city) == 63,
           "maximum weather city length rejected");
    const std::string oversized_city(64, 'C');
    const std::string oversized_json = "{\"city\":\"" + oversized_city + "\"}";
    parse(&root, oversized_json.c_str());
    expect(!xiaozhi_mcp_arguments::parse_weather_city(root.get(), &request),
           "oversized weather city accepted");
}

void test_malformed_argument_roots()
{
    int volume = -1;
    XiaozhiMcpAlarmRequest alarm = {};
    XiaozhiMcpCountdownRequest countdown = {};
    XiaozhiMcpPomodoroRequest pomodoro = {};
    XiaozhiMcpWeatherCityRequest city = {};
    expect(!xiaozhi_mcp_arguments::parse_volume(nullptr, &volume),
           "null volume arguments accepted");
    expect(!xiaozhi_mcp_arguments::parse_alarm(nullptr, &alarm),
           "null alarm arguments accepted");
    expect(!xiaozhi_mcp_arguments::parse_countdown(nullptr, &countdown),
           "null countdown arguments accepted");
    expect(!xiaozhi_mcp_arguments::parse_pomodoro(nullptr, &pomodoro),
           "null pomodoro arguments accepted");
    expect(!xiaozhi_mcp_arguments::parse_weather_city(nullptr, &city),
           "null weather city arguments accepted");

    XiaozhiJsonOwner root;
    parse(&root, "[]");
    expect(!xiaozhi_mcp_arguments::parse_volume(root.get(), &volume),
           "array volume arguments accepted");
    expect(!xiaozhi_mcp_arguments::parse_pomodoro(root.get(), &pomodoro),
           "array pomodoro arguments accepted");
    expect(!xiaozhi_mcp_arguments::parse_weather_city(root.get(), &city),
           "array weather city arguments accepted");
}
} // namespace

int main()
{
    test_volume();
    test_alarm();
    test_target();
    test_countdown();
    test_pomodoro();
    test_weather_city();
    test_malformed_argument_roots();
    std::puts("Xiaozhi MCP argument host tests passed");
    return 0;
}
