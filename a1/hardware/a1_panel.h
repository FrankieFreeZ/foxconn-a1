#ifndef A1_PANEL_H
#define A1_PANEL_H

#include "web/a1_http.h"

/* 创建面板访问与 I2C 诊断共用的互斥锁。 */
void a1_panel_init_lock(void);
/* 启动面板轮询线程。 */
void a1_panel_start(void);
/* 扫描 I2C 地址并返回响应设备。 */
int h_diag_i2cscan(httpd_request_t *req);
/* 执行指定地址的 I2C 诊断读操作。 */
int h_diag_i2c(httpd_request_t *req);

#endif
