#ifndef A1_LED_H
#define A1_LED_H

#include "web/a1_http.h"

#define A1_LED_MODE_FOLLOW    1
#define A1_LED_MODE_ECLIPSE   7
#define A1_LED_MODE_DUSK      8
#define A1_LED_MODE_AURORA    9
#define A1_LED_STANDBY_HUE   200

/* 提供状态接口使用的灯环引脚和上次输出。 */
typedef struct {
    int type, red_pin, green_pin, blue_pin, ws_pin;
    int red, green, blue, scale;
} a1_led_status_t;

/* 初始化灯环发送互斥锁。 */
void a1_led_init_lock(void);
/* 注册灯环调试命令。 */
void a1_led_register_cli(void);
/* 返回当前随速或待机的色相。 */
int a1_led_follow_hue(void);
/* 根据整机配置刷新灯环。 */
void a1_led_refresh(void);
/* 循环切换主题和关灯状态。 */
void a1_led_cycle_mode(void);
/* 返回经过旧配置兼容处理后的灯效。 */
int a1_led_mode(void);
/* 周期推进动态灯效。 */
void a1_led_tick(void);
/* 检查 GPIO 是否属于灯环输出。 */
bool a1_led_uses_pin(int pin);
/* 返回灯环诊断状态供状态接口使用。 */
a1_led_status_t a1_led_status(void);

/* 处理网页灯环参数设置。 */
int h_led(httpd_request_t *req);
/* 设置灯环诊断使用的引脚。 */
int h_diag_ledpin(httpd_request_t *req);
/* 按请求指定的颜色测试灯环通道。 */
int h_diag_ledset(httpd_request_t *req);
/* 启动灯环通道扫描测试。 */
int h_diag_ledsweep(httpd_request_t *req);
/* 启动 WS2812 输出扫描测试。 */
int h_diag_wssweep(httpd_request_t *req);
/* 处理 WS2812 的指定引脚和颜色测试。 */
int h_diag_wsset(httpd_request_t *req);
/* 启动灯环自动诊断。 */
int h_diag_autotest(httpd_request_t *req);

#endif
