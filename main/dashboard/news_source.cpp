// 实现新闻源选择。
#include "news_source.h"

NewsSource news_source_select(bool japanese, bool alt)
{
    if (!japanese) {
        return NewsSource::kIthome;
    }
    return alt ? NewsSource::kYahooJp : NewsSource::kItmedia;
}

const char *news_source_url(NewsSource source)
{
    switch (source) {
    case NewsSource::kItmedia:
        return "https://rss.itmedia.co.jp/rss/2.0/news_bursts.xml";
    case NewsSource::kYahooJp:
        return "https://news.yahoo.co.jp/rss/topics/top-picks.xml";
    case NewsSource::kIthome:
    default:
        return "https://www.ithome.com/rss/";
    }
}

const char *news_source_name(NewsSource source)
{
    switch (source) {
    case NewsSource::kItmedia:
        return "ITmedia";
    case NewsSource::kYahooJp:
        return "Yahoo!";
    case NewsSource::kIthome:
    default:
        return "IT之家";
    }
}

bool news_source_has_alternative(bool japanese)
{
    return japanese;
}
