#ifndef A1_HTTP_H
#define A1_HTTP_H

#include "mico.h"
#include "httpd.h"

/* Web 路由和业务处理函数共用的请求解析与响应接口。 */
/* 向客户端发送 JSON 响应。 */
int send_json(httpd_request_t *req, const char *json);
/* 读取请求中的整数参数，缺省时返回指定值。 */
int get_int_tag(httpd_request_t *req, const char *tag, int fallback);
/* 将请求中的字符串参数复制到调用方缓冲区。 */
void get_str_tag(httpd_request_t *req, const char *tag, char *out, int len);
/* 将字符串转义为可嵌入 JSON 的文本。 */
int json_escape(char *dst, int dstlen, const char *src);

/* 汇总整机运行状态并返回 JSON。 */
int h_status(httpd_request_t *req);
/* 注册路由并启动 HTTP 服务。 */
void a1_web_start(void);

#endif
