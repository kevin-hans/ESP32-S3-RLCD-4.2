// 声明新闻源选择：中文固定 IT之家；日语默认 ITmedia，可在设置里改成 Yahoo!ニュース。纯逻辑。
#pragma once

enum class NewsSource {
    kIthome,
    kItmedia,
    kYahooJp,
};

// japanese：当前界面是否日语；alt：用户是否选了第二个源（只对日语有效）。
NewsSource news_source_select(bool japanese, bool alt);
const char *news_source_url(NewsSource source);
// 设置页上显示的来源名。
const char *news_source_name(NewsSource source);
// 该语言下是否有第二个可选源。
bool news_source_has_alternative(bool japanese);
