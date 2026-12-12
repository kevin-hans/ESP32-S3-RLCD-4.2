// 声明网络文本请求、响应解码和受控日志预览接口。
#pragma once

#include "esp_err.h"
#include "esp_http_client.h"

#include <stddef.h>

struct HttpBuffer {
    char *data;
    size_t len;
    size_t cap;
    bool truncated;
};

esp_err_t http_event_handler(esp_http_client_event_t *evt);
esp_err_t decode_http_body(char *out, size_t out_len, size_t *body_len);
esp_err_t http_get_text(const char *url,
                        char *out,
                        size_t out_len,
                        const char *api_key = nullptr,
                        bool allow_partial = false);
// allow_partial=true：只取前 out_len-1 字节（发 Range 头），响应更大也算成功，用于只要开头几条的 RSS。
void log_response_preview(const char *stage, const char *response);
