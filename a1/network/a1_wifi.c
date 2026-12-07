#include "core/a1_config.h"
#include "core/a1_schedule.h"
#include "network/a1_wifi.h"

#define SOFTAP_SSID_PREFIX "A1_"
#define SOFTAP_IP          "192.168.4.1"

static char              a1_mac[16] = {0};
static char              sta_ip[16] = {0};
static volatile int      softap_mode = 0;
static volatile int      sta_connected = 0;
static volatile int      wifi_evt = -1;
static volatile int      wifi_fail_cnt = 0;
static volatile int      wifi_last_err = 0;   /* 最近一次 WIFI_CONNECT_FAILED 的错误码 */
static volatile int      wifi_fallback_done = 0;

/* 扫描结果 */
#define MAX_SCAN_AP 24
typedef struct { char ssid[33]; int16_t rssi; } ap_item_t;
static ap_item_t scan_ap[MAX_SCAN_AP];
static volatile int scan_count = 0;
static volatile int scan_state = 0;   /* 0=空闲 1=扫描中 2=有结果 */
static volatile int scan_wait = 0;    /* 扫描超时秒数 */

const char *cfg_ssid(void) { return a1_sys_context->micoSystemConfig.ssid; }
/* 读取已保存的 Wi-Fi 密钥供联网使用。 */
static char *cfg_key(void)  { return a1_sys_context->micoSystemConfig.user_key; }

/* ------------------- WiFi ------------------- */
/* 缓存扫描结果并向状态接口标记扫描完成。 */
static void scan_completed_cb(ScanResult *pApList, void *arg)
{
    (void)arg;
    scan_count = 0;
    scan_state = 2;
    scan_wait = 0;
    if (pApList) {
        int n = (unsigned char)pApList->ApNum;
        for (int i = 0; i < n && i < MAX_SCAN_AP; i++) {
            strncpy(scan_ap[i].ssid, pApList->ApList[i].ssid, sizeof(scan_ap[i].ssid) - 1);
            scan_ap[i].rssi = pApList->ApList[i].rssi;
            scan_count++;
        }
    }
    A1_LOG("scan done, %d ap", scan_count);
}

/* 记录 DHCP 分配的地址并更新联网状态。 */
static void dhcp_cb(IPStatusTypedef *pnet, void *arg)
{
    (void)arg;
    if (pnet && pnet->ip[0]) {
        strncpy(sta_ip, pnet->ip, sizeof(sta_ip) - 1);
        sta_connected = 1;
        A1_LOG("got IP %s", sta_ip);
    }
}

/* ---- WiFi 事件回调(诊断/加固) ---- */
/* 根据 MiCO 通知更新站点和热点状态。 */
static void wifi_status_cb(WiFiEvent status, void *arg)
{
    (void)arg;
    wifi_evt = (int)status;
    if (status == NOTIFY_STATION_UP) a1_schedule_start();
    A1_LOG("wifi status changed -> %d", (int)status);
}
/* 保存 Wi-Fi 连接失败代码和次数。 */
static void wifi_fail_cb(OSStatus err, void *arg)
{
    (void)arg;
    wifi_last_err = (int)err;
    wifi_fail_cnt++;
    A1_LOG("wifi connect FAILED err=%d (cnt=%d)", (int)err, wifi_fail_cnt);
}
/* 记录 Wi-Fi 驱动的致命错误通知。 */
static void wifi_fatal_cb(void *arg) { (void)arg; A1_LOG("wifi FATAL error"); }

/* 启动设备配网热点。 */
static void wifi_start_softap(void)
{
    network_InitTypeDef_st n;
    memset(&n, 0, sizeof(n));
    n.wifi_mode = Soft_AP;
    /* 热点名 = A1_ + MAC 后四位; MAC 为空时用固定后缀, 保证热点名有效 */
    char s0 = '0', s1 = '0', s2 = '0', s3 = '0';
    if (a1_mac[9] && a1_mac[10] && a1_mac[12] && a1_mac[13]) {
        s0 = a1_mac[9]; s1 = a1_mac[10]; s2 = a1_mac[12]; s3 = a1_mac[13];
    }
    snprintf(n.wifi_ssid, sizeof(n.wifi_ssid), SOFTAP_SSID_PREFIX "%c%c%c%c", s0, s1, s2, s3);
    strcpy(n.wifi_key, "");
    strcpy((char *)n.local_ip_addr, SOFTAP_IP);
    strcpy((char *)n.net_mask, "255.255.255.0");
    strcpy((char *)n.gateway_ip_addr, SOFTAP_IP);
    n.dhcpMode = DHCP_Server;
    softap_mode = 1;
    sta_connected = 0;
    micoWlanStart(&n);
    A1_LOG("soft ap up: %s @ %s", n.wifi_ssid, SOFTAP_IP);
}

/* 使用已保存的配置发起站点连接。 */
static void wifi_start_sta(void)
{
    network_InitTypeDef_st n;
    memset(&n, 0, sizeof(n));
    strncpy(n.wifi_ssid, cfg_ssid(), sizeof(n.wifi_ssid) - 1);
    strncpy(n.wifi_key, cfg_key(), sizeof(n.wifi_key) - 1);
    n.wifi_mode = Station;
    n.dhcpMode = DHCP_Client;
    n.wifi_retry_interval = 6000;
    softap_mode = 0;
    sta_connected = 0;
    wifi_fallback_done = 0;
    micoWlanStart(&n);
    A1_LOG("sta connect ssid=%s", n.wifi_ssid);
}

/* WiFi 守护: 跟踪连接状态; STA 约 40s 连不上自动回退到热点配网, 保证一定连得上 */
static void a1_wifi_thread(mico_thread_arg_t arg)
{
    (void)arg;
    mico_thread_msleep(12000);          /* 给首次连接时间 */
    int miss = 0;
    while (1) {
        mico_thread_msleep(5000);
        if (softap_mode) { miss = 0; continue; }
        IPStatusTypedef ip;
        if (micoWlanGetIPStatus(&ip, Station) == kNoErr && ip.ip[0] && strcmp(ip.ip, "0.0.0.0") != 0) {
            if (!sta_connected || strncmp(sta_ip, ip.ip, sizeof(sta_ip) - 1) != 0) {
                strncpy(sta_ip, ip.ip, sizeof(sta_ip) - 1);
                A1_LOG("wifi connected ip=%s", sta_ip);
            }
            sta_connected = 1;
            miss = 0;
        } else {
            sta_connected = 0;
            if (++miss >= 7 && !wifi_fallback_done) {
                A1_LOG("STA 连接失败, 先挂断 STA 再回退到热点配网");
                wifi_fallback_done = 1;
                /* 关键修复: micoWlanStart(Soft_AP) 不会停止 StartNetwork() 启动的
                 * 后台重连机制(wifi_retry_interval=6000), 不显式挂断会导致
                 * WIFI_CONNECT_FAILED 持续累计、射频每 6s 被抢占一次,
                 * 客户端连上 SoftAP 后很快被踢。SDK 文档 mico_wlan.h:579-587
                 * 明确 micoWlanSuspendStation() 会一并停止 background retry。 */
                micoWlanSuspendStation();
                mico_thread_msleep(300);
                wifi_start_softap();
            }
        }
    }
}

/* 处理 Wi-Fi 扫描请求并返回已缓存的结果。 */
int h_wifi_scan(httpd_request_t *req)
{
    /* 非阻塞扫描: 前端带 ?start=1 启动, 之后轮询直到 scanning=0 */
    int start = get_int_tag(req, "start", 0);
    if (start && scan_state != 1) {
        scan_count = 0;
        scan_state = 1;
        scan_wait = 15;                 /* 最多等 15s, 由 tick 超时兜底 */
        micoWlanStartScan();
    }
    if (scan_state == 1)
        return send_json(req, "{\"scanning\":1,\"aps\":[]}");

    /* 静态缓冲, 避免每次扫描 malloc/free 造成堆碎片 */
    static char js[2048];
    int n = snprintf(js, sizeof(js), "{\"scanning\":0,\"aps\":[");
    for (int i = 0; i < scan_count && n > 0 && n < (int)sizeof(js); i++) {
        char ssid[33 * 6 + 1];
        json_escape(ssid, sizeof(ssid), scan_ap[i].ssid);
        n += snprintf(js + n, sizeof(js) - n,
                      "%s{\"ssid\":\"%s\",\"rssi\":%d}",
                      i ? "," : "", ssid, scan_ap[i].rssi);
    }
    if (n < 0) n = 0;
    if (n >= (int)sizeof(js)) n = sizeof(js) - 1;
    snprintf(js + n, sizeof(js) - n, "]}");
    return send_json(req, js);
}

/* 返回站点、热点与连接失败状态。 */
int h_wifi_status(httpd_request_t *req)
{
    char js[384];
    char ssid[200];
    system_config_t *sc = a1_sys_context;
    json_escape(ssid, sizeof(ssid), cfg_ssid());
    snprintf(js, sizeof(js),
             "{\"configured\":%d,\"connected\":%d,\"ip\":\"%s\",\"ssid\":\"%s\",\"softap\":%d,\"evt\":%d,\"fails\":%d,\"lasterr\":%d,\"keylen\":%d}",
             strlen(cfg_ssid()) > 0, sta_connected, sta_ip, ssid, softap_mode, wifi_evt, wifi_fail_cnt,
             wifi_last_err, sc->micoSystemConfig.user_keyLength);
    return send_json(req, js);
}

/* 保存新的联网配置并安排重启。 */
int h_wifi_set(httpd_request_t *req)
{
    char ssid[33] = {0}, pass[65] = {0};
    get_str_tag(req, "ssid", ssid, sizeof(ssid));
    get_str_tag(req, "pass", pass, sizeof(pass));
    if (ssid[0] == 0) return send_json(req, "{\"ok\":0,\"err\":\"no ssid\"}");
    system_config_t *sc = a1_sys_context;
    strncpy(sc->micoSystemConfig.ssid, ssid, sizeof(sc->micoSystemConfig.ssid) - 1);
    strncpy(sc->micoSystemConfig.user_key, pass, sizeof(sc->micoSystemConfig.user_key) - 1);
    sc->micoSystemConfig.user_keyLength = strlen(pass);
    sc->micoSystemConfig.configured = allConfigured;
    mico_system_context_update(a1_sys_context);
    send_json(req, "{\"ok\":1}");
    A1_LOG("wifi set to %s, rebooting", ssid);
    mico_thread_msleep(500);
    mico_system_power_perform(a1_sys_context, eState_Software_Reset);
    return kNoErr;
}

/* 清除仅用于联网的凭据，重启后由应用启动配网热点。 */
void a1_wifi_reset_credentials(void)
{
    if (!cfg_ssid()[0] && a1_wifi_softap_active()) return;

    mico_sys_config_t *wifi = &a1_sys_context->micoSystemConfig;
    mico_sys_config_t previous = *wifi;
    memset(wifi->ssid, 0, sizeof(wifi->ssid));
    memset(wifi->user_key, 0, sizeof(wifi->user_key));
    memset(wifi->key, 0, sizeof(wifi->key));
    memset(wifi->bssid, 0, sizeof(wifi->bssid));
    wifi->user_keyLength = 0;
    wifi->keyLength = 0;
    wifi->channel = 0;
    wifi->configured = unConfigured;

    OSStatus rc = mico_system_context_update(a1_sys_context);
    if (rc != kNoErr) {
        *wifi = previous;
        A1_LOG("Wi-Fi reset save failed: %d", rc);
        return;
    }

    A1_LOG("Wi-Fi credentials cleared, rebooting into setup");
    mico_system_power_perform(a1_sys_context, eState_Software_Reset);
}

/* 返回站点当前是否已联网。 */
bool a1_wifi_is_up(void)
{
    IPStatusTypedef ip;
    if (micoWlanGetIPStatus(&ip, Station) != kNoErr) return false;
    return (ip.ip[0] && strcmp(ip.ip, "0.0.0.0") != 0);   /* 0.0.0.0 视为未连接 */
}

/* 读取本机 MAC 地址用于设备标识。 */
void a1_wifi_read_mac(void)
{
    IPStatusTypedef ip;
    if (micoWlanGetIPStatus(&ip, Station) == kNoErr) strncpy(a1_mac, ip.mac, sizeof(a1_mac) - 1);
    A1_LOG("step: mac=%s", a1_mac);
}

/* 注册 MiCO 网络状态通知。 */
void a1_wifi_register_events(void)
{
    mico_system_notify_register(mico_notify_WIFI_SCAN_COMPLETED, scan_completed_cb, NULL);
    mico_system_notify_register(mico_notify_DHCP_COMPLETED, dhcp_cb, NULL);
    mico_system_notify_register(mico_notify_WIFI_STATUS_CHANGED, wifi_status_cb, NULL);
    mico_system_notify_register(mico_notify_WIFI_CONNECT_FAILED, wifi_fail_cb, NULL);
    mico_system_notify_register(mico_notify_WIFI_Fatal_ERROR, wifi_fatal_cb, NULL);
    A1_LOG("step: notify reg");
}

/* 根据配网状态选择站点连接或配网热点。 */
void a1_wifi_start(void)
{
    if (strlen(cfg_ssid()) > 0) wifi_start_sta();
    else wifi_start_softap();
    A1_LOG("step: wifi started");
}

/* 启动 Wi-Fi 连接监测线程。 */
void a1_wifi_start_monitor(void)
{
    mico_rtos_create_thread(NULL, MICO_APPLICATION_PRIORITY, "wifi", a1_wifi_thread, 0x800, 0);
}

/* 检查 Wi-Fi 扫描是否超时。 */
void a1_wifi_tick(void)
{
    if (scan_wait > 0 && --scan_wait == 0 && scan_state == 1) {
        scan_state = 2;
        A1_LOG("wifi scan timeout");
    }
}

/* 返回用于设备标识的 MAC 地址字符串。 */
const char *a1_wifi_mac(void)
{
    return a1_mac;
}

/* 返回当前保存的站点 IP 地址字符串。 */
const char *a1_wifi_ip(void)
{
    return sta_ip;
}

/* 返回配网热点标志。 */
bool a1_wifi_softap_active(void)
{
    return softap_mode != 0;
}
