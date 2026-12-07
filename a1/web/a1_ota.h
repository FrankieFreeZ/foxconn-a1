#ifndef A1_OTA_H
#define A1_OTA_H

#include "web/a1_http.h"

/* 根据请求中的 URL 启动 OTA 下载。 */
int h_ota(httpd_request_t *req);
/* 接收上传的固件并调用 OTA 写入流程。 */
int h_ota_upload(httpd_request_t *req);

#endif
