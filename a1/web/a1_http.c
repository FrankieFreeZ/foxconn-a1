#include "core/a1_config.h"
#include "core/a1_filter.h"
#include "hardware/a1_hardware.h"
#include "hardware/a1_dht11.h"
#include "web/a1_http.h"
#include "hardware/a1_led.h"
#include "network/a1_mqtt.h"
#include "web/a1_ota.h"
#include "hardware/a1_panel.h"
#include "core/a1_schedule.h"
#include "network/a1_wifi.h"
#include "http_parse.h"
#include "http-strings.h"
#include "mico_hal/mico_rng.h"

static uint32_t boot_id[2];

/* ------------------- HTTP ------------------- */
#define HDRS (HTTPD_HDR_ADD_SERVER | HTTPD_HDR_ADD_CONN_CLOSE | HTTPD_HDR_ADD_PRAGMA_NO_CACHE)

/* 向客户端发送 JSON 响应。 */
int send_json(httpd_request_t *req, const char *js)
{
    httpd_send_all_header(req, HTTP_RES_200, strlen(js), HTTP_CONTENT_JSON_STR);
    httpd_send_body(req->sock, (const unsigned char *)js, strlen(js));
    return kNoErr;
}
/* 按字节长度发送只读网页资源，并在结束响应头前声明 gzip。 */
static int send_asset(httpd_request_t *req, const unsigned char *start,
                      const unsigned char *end, const char *type, bool gzip)
{
    int sock = req->sock;
    uint32_t size = (uintptr_t)end - (uintptr_t)start;
    char length[12];
    snprintf(length, sizeof(length), "%lu", (unsigned long)size);

    int rc = httpd_purge_headers(sock);
    if (rc == kNoErr) rc = httpd_send(sock, HTTP_RES_200, strlen(HTTP_RES_200));
    if (rc == kNoErr) rc = httpd_send_header(sock, "Connection", "close");
    if (rc == kNoErr) rc = httpd_send_header(sock, "Cache-Control", "no-store");
    if (rc == kNoErr) rc = httpd_send_header(sock, "Content-Type", type);
    if (rc == kNoErr && gzip) rc = httpd_send_header(sock, "Content-Encoding", "gzip");
    if (rc == kNoErr) rc = httpd_send_header(sock, "Content-Length", length);
    if (rc == kNoErr) rc = httpd_send_crlf(sock);
    if (rc != kNoErr || req->type == HTTPD_REQ_TYPE_HEAD) return rc;
    return httpd_send_body(sock, start, size);
}
/* 读取请求中的整数参数，缺省时返回指定值。 */
int get_int_tag(httpd_request_t *req, const char *tag, int def)
{
    char b[16] = {0};
    if (httpd_get_tag_from_url(req, (char *)tag, b, sizeof(b) - 1) != kNoErr) return def;
    if (b[0] == 0) return def;
    return (int)strtol(b, NULL, 0);   /* 支持 0x 十六进制 */
}
/* 将请求中的字符串参数复制到调用方缓冲区。 */
void get_str_tag(httpd_request_t *req, const char *tag, char *out, int len)
{
    out[0] = 0;
    httpd_get_tag_from_url(req, (char *)tag, out, len - 1);
}

/* 把字符串转义成 JSON 字符串内容(不含首尾引号), 避免 SSID 里的 " \ 破坏 JSON */
int json_escape(char *dst, int dstlen, const char *src)
{
    int n = 0;
    for (; src && *src; src++) {
        unsigned char c = (unsigned char)*src;
        const char *esc = NULL; char tmp[8];
        if (c == '"')       esc = "\\\"";
        else if (c == '\\') esc = "\\\\";
        else if (c == '\n') esc = "\\n";
        else if (c == '\r') esc = "\\r";
        else if (c == '\t') esc = "\\t";
        else if (c < 0x20) { snprintf(tmp, sizeof(tmp), "\\u%04x", c); esc = tmp; }
        if (esc) {
            int l = strlen(esc);
            if (n + l >= dstlen) break;
            memcpy(dst + n, esc, l); n += l;
        } else {
            if (n + 1 >= dstlen) break;
            dst[n++] = (char)c;
        }
    }
    if (dstlen > 0) dst[n < dstlen ? n : dstlen - 1] = 0;
    return n;
}

/* 汇总整机运行状态并返回 JSON。 */
int h_status(httpd_request_t *req)
{
    a1_led_status_t led = a1_led_status();
    a1_filter_status_t filter = a1_filter_status();
    a1_countdown_status_t countdown = a1_countdown_status();
    char js[1600];
    char essid[200];
#if A1_ENABLE_DHT11
    char dht11[A1_DHT11_JSON_SIZE];
    a1_dht11_json(dht11, sizeof(dht11));
#endif
    json_escape(essid, sizeof(essid), cfg_ssid());
    int n = snprintf(js, sizeof(js),
        "{\"mac\":\"%s\",\"ip\":\"%s\",\"softap\":%d,"
        "\"power\":%d,\"speed\":%d,\"mode\":%d,\"led\":%d,\"lock\":%d,"
        "\"led_mode\":%d,\"led_hue\":%d,\"led_bright\":%d,\"led_type\":%d,"
        "\"led_r\":%d,\"led_g\":%d,\"led_b\":%d,\"led_ws\":%d,"
        "\"out_r\":%d,\"out_g\":%d,\"out_b\":%d,\"ws_scale\":%d,"
        "\"night_en\":%d,\"night_on\":%d,\"night_off\":%d,"
        "\"cd_sec\":%ld,\"cd_action\":%d,"
        "\"rpm\":%lu,\"filter\":%lu,\"total\":%lu,"
        "\"filter_equiv\":%lu,\"filter_life\":%u,\"filter_remaining\":%lu,\"filter_percent\":%u,\"filter_migrated\":%d,"
        "\"ssid\":\"%s\",\"ver\":\"%s\",\"boot_id\":\"%08lx%08lx\""
#if A1_ENABLE_DHT11
        ",\"dht11\":%s"
#endif
        ",\"task\":[",
        a1_wifi_mac(), a1_wifi_ip(), a1_wifi_softap_active(),
        cfg->power, a1_fan_target_speed(), cfg->mode, cfg->led, cfg->lock,
        a1_led_mode(), a1_led_follow_hue(), cfg->led_bright, led.type,
        led.red_pin, led.green_pin, led.blue_pin, led.ws_pin,
        led.red, led.green, led.blue, led.scale,
        cfg->night_en, cfg->night_on, cfg->night_off,
        (long)countdown.seconds, countdown.action,
        (unsigned long)a1_fan_rpm(), (unsigned long)filter.runtime_seconds,
        (unsigned long)cfg->total_seconds, (unsigned long)filter.equivalent_seconds,
        filter.rating_hours, (unsigned long)filter.remaining_seconds, filter.percent, filter.migrated,
        essid, a1_version, (unsigned long)boot_id[0], (unsigned long)boot_id[1]
#if A1_ENABLE_DHT11
        , dht11
#endif
    );
    for (int i = 0; i < 5 && n > 0 && n < (int)sizeof(js); i++) {
        n += snprintf(js + n, sizeof(js) - n,
            "%s{\"h\":%d,\"m\":%d,\"r\":%d,\"a\":%d,\"on\":%d}",
            i ? "," : "", cfg->task[i].hour, cfg->task[i].minute,
            cfg->task[i].repeat, cfg->task[i].action, cfg->task[i].on);
    }
    if (n < 0) n = 0;
    if (n >= (int)sizeof(js)) n = sizeof(js) - 1;
    snprintf(js + n, sizeof(js) - n, "]}");
    return send_json(req, js);
}
/* 处理网页开关机请求。 */
static int h_power(httpd_request_t *req)
{
    int value = get_int_tag(req, "value", -1);
    if (value == 0 || value == 1) {
        a1_set_power(value == 1);
        a1_apply();
        cfg_dirty = 1;
    }
    return h_status(req);
}

/* 处理网页手动调速请求并延迟保存。 */
static int h_speed(httpd_request_t *req)
{
    int speed = get_int_tag(req, "value", -1);
    if (speed >= 0 && speed <= 100) {
        a1_set_manual_speed(speed, false);
        a1_set_power(speed > 0);
        if (speed > 0) a1_apply_fan();
        else a1_apply();
        cfg_dirty = 1;
        g_panel_hold = 2;
    }
    return h_status(req);
}

/* 处理网页运行模式切换请求。 */
static int h_mode(httpd_request_t *req)
{
    int mode = get_int_tag(req, "value", -1);
    if (mode >= 0 && mode <= 6) {
        cfg->mode = mode;
        a1_set_power(mode != 0);
        a1_apply();
        cfg_dirty = 1;
    }
    return h_status(req);
}

/* 处理网页童锁设置请求。 */
static int h_lock(httpd_request_t *req){ int v=get_int_tag(req,"value",-1); if(v==0||v==1) cfg->lock=v; a1_apply(); cfg_dirty = 1; return h_status(req);}
/* 清零并保存滤芯累计时间。 */
static int h_filter_reset(httpd_request_t *req)
{
    a1_filter_reset();
    if (mico_system_context_update(a1_sys_context) != kNoErr)
        return send_json(req, "{\"ok\":0,\"err\":\"save\"}");
    return h_status(req);
}

/* 保存网页设定的滤芯额定寿命。 */
static int h_filter_rating(httpd_request_t *req)
{
    int hours = get_int_tag(req, "hours", -1);
    if (hours < 0 || !a1_filter_set_rating((unsigned)hours))
        return send_json(req, "{\"ok\":0,\"err\":\"hours\"}");
    return h_status(req);
}
/* 先响应客户端，再请求软件复位。 */
static int h_reboot(httpd_request_t *req){ send_json(req,"{\"ok\":1}"); mico_thread_msleep(300); mico_system_power_perform(a1_sys_context, eState_Software_Reset); return kNoErr;}
/* 先响应客户端，再请求恢复出厂配置。 */
static int h_factory(httpd_request_t *req){ send_json(req,"{\"ok\":1}"); mico_thread_msleep(300); mico_system_context_restore(a1_sys_context); return kNoErr;}

extern const unsigned char page_setup[], page_setup_end[];
extern const unsigned char page_ctrl[], page_ctrl_end[];
extern const unsigned char purifier_webp[], purifier_webp_end[];
extern const unsigned char favicon_ico[], favicon_ico_end[];

/* 显式路径可以从配网页和控制页相互跳转。 */
static int h_setup(httpd_request_t *req)
{
    return send_asset(req, page_setup, page_setup_end, "text/html; charset=utf-8", true);
}

/* 返回 V4 设备控制页。 */
static int h_control(httpd_request_t *req)
{
    return send_asset(req, page_ctrl, page_ctrl_end, "text/html; charset=utf-8", true);
}

/* 返回 V4 设备主图，浏览器负责解码。 */
static int h_purifier_image(httpd_request_t *req)
{
    return send_asset(req, purifier_webp, purifier_webp_end, "image/webp", false);
}

/* 根据当前联网状态提供控制页或配网页。 */
static int h_root(httpd_request_t *req)
{
    const char *ssid = cfg_ssid();
    if (strlen(ssid) == 0 || a1_wifi_softap_active())
        return h_setup(req);
    return h_control(req);
}

/* 返回诊断页面所需的内存信息。 */
static int h_diag_mem(httpd_request_t *req)
{
    micoMemInfo_t *m = MicoGetMemoryInfo();
    char js[160];
    if (m) snprintf(js, sizeof(js),
                    "{\"free\":%d,\"total\":%d,\"alloc\":%d,\"chunks\":%d}",
                    m->free_memory, m->total_memory, m->allocted_memory, m->num_of_chunks);
    else snprintf(js, sizeof(js), "{\"ok\":0}");
    return send_json(req, js);
}

/* 应答浏览器的站点图标请求。 */
static int h_favicon(httpd_request_t *req)
{
    return send_asset(req, favicon_ico, favicon_ico_end, "image/x-icon", false);
}
/* 诊断接口共用路由，保留各路径并给网页资源腾出 SDK 路由槽。 */
static int h_diagnostics(httpd_request_t *req)
{
    static const struct {
        const char *name;
        int (*handler)(httpd_request_t *);
    } routes[] = {
        {"pwm", h_diag_pwm},
        {"pwmstop", h_diag_pwmstop},
        {"gpio", h_diag_gpio},
        {"gpioread", h_diag_gpioread},
        {"ledpin", h_diag_ledpin},
        {"ledset", h_diag_ledset},
        {"ledsweep", h_diag_ledsweep},
        {"wssweep", h_diag_wssweep},
        {"wsset", h_diag_wsset},
        {"autotest", h_diag_autotest},
        {"i2cscan", h_diag_i2cscan},
        {"i2c", h_diag_i2c},
        {"mem", h_diag_mem},
    };
    const char prefix[] = "/api/diag/";
    if (strncmp(req->filename, prefix, sizeof(prefix) - 1) == 0) {
        const char *name = req->filename + sizeof(prefix) - 1;
        size_t length = strcspn(name, "?/");
        for (size_t i = 0; i < sizeof(routes) / sizeof(routes[0]); i++) {
            if (length == strlen(routes[i].name) && strncmp(name, routes[i].name, length) == 0) {
                const char *tail = name + length;
                while (*tail == '/') tail++;
                if (*tail == '\0' || *tail == '?') return routes[i].handler(req);
            }
        }
    }
    return httpd_send_all_header(req, HTTP_RES_404, 0, "text/plain");
}

static struct httpd_wsgi_call handlers[] = {
    {"/",                 HDRS, 0, h_root,        NULL, NULL, NULL},
    {"/control.html",     HDRS, 0, h_control,     NULL, NULL, NULL},
    {"/setup.html",       HDRS, 0, h_setup,       NULL, NULL, NULL},
    {"/purifier.webp",    HDRS, 0, h_purifier_image, NULL, NULL, NULL},
    {"/favicon.ico",      HDRS, 0, h_favicon,     NULL, NULL, NULL},
    {"/api/status",       HDRS, 0, h_status,      NULL, NULL, NULL},
#if A1_ENABLE_DHT11
    {"/api/dht11/history", HDRS, 0, a1_dht11_history_http, NULL, NULL, NULL},
#endif
    {"/api/power",        HDRS, 0, h_power,       NULL, NULL, NULL},
    {"/api/speed",        HDRS, 0, h_speed,       NULL, NULL, NULL},
    {"/api/mode",         HDRS, 0, h_mode,        NULL, NULL, NULL},
    {"/api/led",          HDRS, 0, h_led,         NULL, NULL, NULL},
    {"/api/lock",         HDRS, 0, h_lock,        NULL, NULL, NULL},
    {"/api/filter/reset", HDRS, 0, h_filter_reset, NULL, NULL, NULL},
    {"/api/filter/rating", HDRS, 0, h_filter_rating, NULL, NULL, NULL},
    {"/api/reboot",       HDRS, 0, h_reboot,      NULL, NULL, NULL},
    {"/api/factory",      HDRS, 0, h_factory,     NULL, NULL, NULL},
    {"/api/wifi/scan",    HDRS, 0, h_wifi_scan,   NULL, NULL, NULL},
    {"/api/wifi/status",  HDRS, 0, h_wifi_status, NULL, NULL, NULL},
    {"/api/wifi/set",     HDRS, 0, h_wifi_set,    NULL, NULL, NULL},
    {"/api/mqtt",         HDRS, 0, h_mqtt,        h_mqtt, NULL, NULL},
    {"/api/ota",          HDRS, 0, h_ota,         NULL, NULL, NULL},
    {"/api/ota_upload",   HDRS, 0, NULL,          h_ota_upload, NULL, NULL},
    {"/api/task",         HDRS, 0, h_task,        NULL, NULL, NULL},
    {"/api/countdown",    HDRS, 0, h_countdown,   NULL, NULL, NULL},
    {"/api/diag/",         HDRS, APP_HTTP_FLAGS_NO_EXACT_MATCH, h_diagnostics, NULL, NULL, NULL},
};

/* 注册路由并启动 HTTP 服务。 */
void a1_web_start(void)
{
    if (MicoRandomNumberRead(boot_id, sizeof(boot_id)) != kNoErr)
        memset(boot_id, 0, sizeof(boot_id));
    httpd_init();
    httpd_start();
    httpd_register_wsgi_handlers(handlers, sizeof(handlers) / sizeof(handlers[0]));
    A1_LOG("httpd started");
}
