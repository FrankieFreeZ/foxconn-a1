#include "core/a1_config.h"
#include "hardware/a1_hardware.h"
#include "core/a1_schedule.h"
#include "sntp.h"
#include <time.h>

#define A1_SNTP_BOOT_RETRY_MS 15000U
#define A1_SNTP_INTERVAL_MS 60000U
#define A1_MIN_VALID_UTC ((time_t)1735689600L) /* 2025-01-01 UTC */

/* 倒计时: 剩余秒数(0=未启用), 动作 0=关机 1=开机 */
static volatile int32_t g_cd_sec = 0;
static volatile int     g_cd_action = 0;

/* ================= 定时对时 + 定时任务 ================= */
static volatile bool time_synced = false;
static bool sntp_regular_polling;
/* 记录 SNTP 时间已完成同步。 */
static void sntp_synced_cb(void)
{
    time_synced = true;
    A1_LOG("sntp time synced: utc=%ld", (long)time(NULL));
}

/* 巴法只在 SNTP 已对时且系统时间处于可用范围后启动 TLS。 */
bool a1_schedule_time_ready(void)
{
    return time_synced && time(NULL) >= A1_MIN_VALID_UTC;
}

/* 执行定时任务指定的开关机动作。 */
static void task_apply(uint8_t action){
    if (action == 0) { a1_set_power(false); }
    else { a1_set_power(true); if (cfg->speed < 1) cfg->speed = 25; cfg->mode = 0; }
    A1_LOG("TIMER action=%d", action);
    a1_apply(); cfg_dirty = 1;
}
/* 检查并执行当前时间到期的定时任务。 */
static void tasks_check(void)
{
    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    if (!tm) return;
    int day = (tm->tm_wday + 6) % 7;   /* Mon=0 .. Sun=6 */
    for (int i = 0; i < 5; i++) {
        if (!cfg->task[i].on) continue;
        if (cfg->task[i].hour != tm->tm_hour || cfg->task[i].minute != tm->tm_min) continue;
        if (cfg->task[i].repeat == 0) { task_apply(cfg->task[i].action); cfg->task[i].on = 0; cfg_dirty = 1; }
        else if (cfg->task[i].repeat & (1 << day)) { task_apply(cfg->task[i].action); }
    }
}

/* 灯环夜灯定时: 到点在 [on, off) 区间内点亮, 之外熄灭 (支持跨午夜) */
static void night_check(void)
{
    if (!cfg->night_en || cfg->night_on < 0 || cfg->night_off < 0) return;
    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    if (!tm) return;
    int now = tm->tm_hour * 60 + tm->tm_min;
    int on = cfg->night_on, off = cfg->night_off, want;
    if (on == off) return;
    else if (on < off) want = (now >= on && now < off);
    else               want = (now >= on || now < off);
    if (a1_sleep_active()) want = 0;
    if (want != cfg->led) {
        cfg->led = want ? 1 : 0;
        A1_LOG("NIGHT led -> %d", cfg->led);
        cfg_dirty = 1; a1_apply();
    }
}

/* 处理网页定时任务配置。 */
int h_task(httpd_request_t *req)
{
    int i = get_int_tag(req, "i", -1);
    if (i < 0 || i > 4) return send_json(req, "{\"ok\":0}");
    int v;
    if ((v=get_int_tag(req,"hour",-1))>=0) cfg->task[i].hour=v;
    if ((v=get_int_tag(req,"minute",-1))>=0) cfg->task[i].minute=v;
    if ((v=get_int_tag(req,"repeat",-1))>=0) cfg->task[i].repeat=v;
    if ((v=get_int_tag(req,"action",-1))>=0) cfg->task[i].action=v;
    if ((v=get_int_tag(req,"on",-1))>=0) cfg->task[i].on=v?1:0;
    mico_system_context_update(a1_sys_context);
    char js[128];
    snprintf(js,sizeof(js),"{\"ok\":1,\"i\":%d,\"h\":%d,\"m\":%d,\"rpt\":%d,\"act\":%d,\"on\":%d}",
             i,cfg->task[i].hour,cfg->task[i].minute,cfg->task[i].repeat,cfg->task[i].action,cfg->task[i].on);
    return send_json(req, js);
}

/* 处理网页倒计时设置请求。 */
int h_countdown(httpd_request_t *req)
{
    int sec = get_int_tag(req, "sec", -1);
    int act = get_int_tag(req, "action", -1);
    if (sec >= 0) {
        g_cd_sec = sec;
        if (act == 0 || act == 1) g_cd_action = act;
        A1_LOG("COUNTDOWN set %d sec, action=%d", (int)g_cd_sec, g_cd_action);
    }
    return h_status(req);
}

/* 启动周期性 SNTP 时间同步。 */
void a1_schedule_start(void)
{
    static bool started;
    if (started) return;
    OSStatus rc = sntp_start_auto_time_sync(A1_SNTP_BOOT_RETRY_MS, sntp_synced_cb);
    started = rc == kNoErr;
    A1_LOG("sntp start after station up: rc=%d", (int)rc);
}

/* 按秒推进倒计时并执行到期动作。 */
void a1_countdown_tick(void)
{
    if (g_cd_sec > 0) {
        g_cd_sec--;
        if (g_cd_sec == 0) {
            if (g_cd_action) { a1_set_power(true); if (cfg->speed < 1) cfg->speed = 25; }
            else a1_set_power(false);
            A1_LOG("COUNTDOWN done -> power=%d", cfg->power);
            a1_apply(); cfg_dirty = 1;
        }
    }
}

/* 检查定时任务和夜间状态。 */
void a1_schedule_tick(void)
{
    static int last_min = -1;
    if (!sntp_regular_polling && a1_schedule_time_ready()) {
        OSStatus rc = sntp_stop_auto_time_sync();
        if (rc == kNoErr) {
            sntp_regular_polling = true;
            rc = sntp_start_auto_time_sync(A1_SNTP_INTERVAL_MS, sntp_synced_cb);
            A1_LOG("sntp regular polling: rc=%d", (int)rc);
        }
    }
    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    if (time_synced && tm && tm->tm_min != last_min) {
        last_min = tm->tm_min;
        tasks_check();
        night_check();
    }
}

/* 返回剩余时间和倒计时动作。 */
a1_countdown_status_t a1_countdown_status(void)
{
    return (a1_countdown_status_t){ .seconds = g_cd_sec, .action = g_cd_action };
}
