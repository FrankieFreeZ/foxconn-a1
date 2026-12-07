#ifndef A1_DHT11_H
#define A1_DHT11_H

#include "web/a1_http.h"
#include <stddef.h>

/* 当前温湿度 JSON 的缓冲区大小，包含结尾空字符。 */
#define A1_DHT11_JSON_SIZE 96U

/* 启动模块 9 脚的 DHT11 后台采样。 */
void a1_dht11_start(void);

/* 将最近一次有效读数或首次采样状态写成 JSON 对象。 */
void a1_dht11_json(char *output, size_t size);

/* 返回历史温湿度均值。 */
int a1_dht11_history_http(httpd_request_t *req);

#endif
