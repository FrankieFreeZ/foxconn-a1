#ifndef A1_WIFI_H
#define A1_WIFI_H

#include "web/a1_http.h"

/* 读取本机 MAC 地址用于设备标识。 */
void a1_wifi_read_mac(void);
/* 注册 MiCO 网络状态通知。 */
void a1_wifi_register_events(void);
/* 根据配网状态选择站点连接或配网热点。 */
void a1_wifi_start(void);
/* 清除 Wi-Fi 凭据并重启进入配网。 */
void a1_wifi_reset_credentials(void);
/* 启动 Wi-Fi 连接监测线程。 */
void a1_wifi_start_monitor(void);
/* 检查 Wi-Fi 扫描是否超时。 */
void a1_wifi_tick(void);
/* 返回站点当前是否已联网。 */
bool a1_wifi_is_up(void);
/* 返回配网热点标志。 */
bool a1_wifi_softap_active(void);
/* 返回用于设备标识的 MAC 地址字符串。 */
const char *a1_wifi_mac(void);
/* 返回当前保存的站点 IP 地址字符串。 */
const char *a1_wifi_ip(void);
/* 读取已保存的 Wi-Fi 网络名称。 */
const char *cfg_ssid(void);

/* 处理 Wi-Fi 扫描请求并返回已缓存的结果。 */
int h_wifi_scan(httpd_request_t *req);
/* 返回站点、热点与连接失败状态。 */
int h_wifi_status(httpd_request_t *req);
/* 保存新的联网配置并安排重启。 */
int h_wifi_set(httpd_request_t *req);

#endif
