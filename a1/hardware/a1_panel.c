#include "core/a1_config.h"
#include "core/a1_filter.h"
#include "hardware/a1_hardware.h"
#include "hardware/a1_led.h"
#include "hardware/a1_panel.h"
#include "core/a1_schedule.h"
#include "network/a1_wifi.h"
#include "mico_board.h"

/* ---------------- PM2.5 (I2C) ---------------- */
static mico_i2c_device_t g_i2cdev;
static mico_mutex_t      g_i2c_mux;

/* ---------------- 面板 (I2C 0x08) ---------------- */
#define PANEL_I2C_ADDR 0x08
#define PANEL_WIFI_KEY_BYTE 2U
#define PANEL_WIFI_KEY_MASK 0x01U
#define PANEL_WIFI_LONG_PRESS_MS 5000U
#define PANEL_WIFI_SAMPLE_GAP_MS 400U
static mico_i2c_device_t g_panel_i2c;
static bool              g_panel_i2c_ready = false;

/* 面板 I2C 只初始化一次, 不要每次读取都 init/finalize(会明显拖慢滑条) */
static bool panel_i2c_ensure(void)
{
    if (g_panel_i2c_ready) return true;
    memset(&g_panel_i2c, 0, sizeof(g_panel_i2c));
    g_panel_i2c.port = MICO_I2C_1;
    g_panel_i2c.address = PANEL_I2C_ADDR;
    g_panel_i2c.address_width = I2C_ADDRESS_WIDTH_7BIT;
    g_panel_i2c.speed_mode = I2C_STANDARD_SPEED_MODE;
    if (MicoI2cInitialize(&g_panel_i2c) == kNoErr) {
        g_panel_i2c_ready = true;
        return true;
    }
    return false;
}
/* 读取一帧面板数据。 */
static bool panel_read(uint8_t *rx)
{
    bool ok = false;
    mico_rtos_lock_mutex(&g_i2c_mux);
    if (panel_i2c_ensure()) {
        uint8_t tx[1] = {0x00}; mico_i2c_message_t m;
        OSStatus e = MicoI2cBuildCombinedMessage(&m, tx, rx, 1, 4, 2);
        if (e == kNoErr) e = MicoI2cTransfer(&g_panel_i2c, &m, 1);
        if (e != kNoErr) {                 /* 失败时丢掉句柄, 下次重新初始化 */
            MicoI2cFinalize(&g_panel_i2c);
            g_panel_i2c_ready = false;
        }
        ok = (e == kNoErr);
    }
    mico_rtos_unlock_mutex(&g_i2c_mux);
    return ok;
}

/* ---------------- 诊断: I2C / GPIO 读 ---------------- */
/* 为面板或诊断配置指定地址的 I2C 设备。 */
static bool i2c_setup(int addr7)
{
    g_i2cdev.port = MICO_I2C_1;
    g_i2cdev.address = (uint16_t)addr7;
    g_i2cdev.address_width = I2C_ADDRESS_WIDTH_7BIT;
    g_i2cdev.speed_mode = I2C_STANDARD_SPEED_MODE;
    return (MicoI2cInitialize(&g_i2cdev) == kNoErr);
}
/* 扫描 I2C 地址并返回响应设备。 */
int h_diag_i2cscan(httpd_request_t *req)
{
    static char js[1280];   /* 静态缓冲, 避免堆分配 */
    mico_rtos_lock_mutex(&g_i2c_mux);
    int n = snprintf(js, sizeof(js), "{\"found\":[");
    int first = 1;
    for (int a = 0x08; a <= 0x77; a++) {
        if (i2c_setup(a)) {
            uint8_t tx[1] = {0}; mico_i2c_message_t m;
            if (MicoI2cBuildTxMessage(&m, tx, 1, 2) == kNoErr &&
                MicoI2cTransfer(&g_i2cdev, &m, 1) == kNoErr) {
                if (n < (int)sizeof(js) - 8)
                    n += snprintf(js + n, sizeof(js) - n, "%s\"0x%02X\"", first ? "" : ",", a);
                first = 0;
            }
            MicoI2cFinalize(&g_i2cdev);
        }
    }
    if (n < 0) n = 0;
    if (n >= (int)sizeof(js)) n = sizeof(js) - 1;
    snprintf(js + n, sizeof(js) - n, "]}");
    g_panel_i2c_ready = false;   /* 诊断动过 I2C 端口, 面板下次重新初始化 */
    mico_rtos_unlock_mutex(&g_i2c_mux);
    return send_json(req, js);
}
/* 执行指定地址的 I2C 诊断读操作。 */
int h_diag_i2c(httpd_request_t *req)
{
    int addr = get_int_tag(req, "addr", -1);
    int reg  = get_int_tag(req, "reg", -1);
    int cnt  = get_int_tag(req, "n", 1);
    char js[160];
    if (addr < 0) return send_json(req, "{\"ok\":0,\"err\":\"addr\"}");
    if (cnt < 1 || cnt > 16) cnt = 1;
    mico_rtos_lock_mutex(&g_i2c_mux);
    if (!i2c_setup(addr)) { mico_rtos_unlock_mutex(&g_i2c_mux); return send_json(req, "{\"ok\":0,\"err\":\"init\"}"); }
    uint8_t rx[16] = {0}; mico_i2c_message_t m; OSStatus err;
    if (reg >= 0) { uint8_t tx[1] = {(uint8_t)reg};
        err = MicoI2cBuildCombinedMessage(&m, tx, rx, 1, cnt, 2); }
    else err = MicoI2cBuildRxMessage(&m, rx, cnt, 2);
    if (err == kNoErr) err = MicoI2cTransfer(&g_i2cdev, &m, 1);
    MicoI2cFinalize(&g_i2cdev);
    g_panel_i2c_ready = false;   /* 诊断动过 I2C 端口, 面板下次重新初始化 */
    A1_LOG("diag i2c addr=0x%02X reg=%d n=%d -> %d", addr, reg, cnt, err);
    mico_rtos_unlock_mutex(&g_i2c_mux);
    int k = sprintf(js, "{\"ok\":%d,\"data\":[", err == kNoErr ? 1 : 0);
    for (int i = 0; i < cnt; i++) k += sprintf(js + k, "%s%d", i ? "," : "", rx[i]);
    sprintf(js + k, "]}");
    return send_json(req, js);
}

/* ------------------- 后台线程 ------------------- */
/* 按住达到门槛时重置一次，短按在松开时切换灯效。 */
static void panel_wifi_key_update(bool pressed, uint32_t now)
{
    static bool is_down, long_handled;
    static uint32_t pressed_at, last_sample;
    if (now - last_sample > PANEL_WIFI_SAMPLE_GAP_MS && !long_handled)
        is_down = false;
    last_sample = now;

    if (!pressed) {
        if (is_down && !long_handled) a1_led_cycle_mode();
        is_down = false;
        long_handled = false;
        return;
    }
    if (!is_down) {
        is_down = true;
        pressed_at = now;
    } else if (!long_handled && now - pressed_at >= PANEL_WIFI_LONG_PRESS_MS) {
        long_handled = true;
        a1_wifi_reset_credentials();
    }
}

/* 轮询面板输入并调度各模块的秒级维护任务。 */
static void a1_tick_thread(mico_thread_arg_t arg)
{
    (void)arg;
    int bprev = 1, hold = 0; int sec = 0; int panel_key_prev = 0;
    while (1) {
        mico_thread_msleep(50);
        int b = MicoGpioInputGet(A1_BUTTON_GPIO);
        if (b == 0 && bprev == 1) hold = 0;      /* 按下开始 */
        if (b == 0) hold++;
        if (b == 1 && bprev == 0) {              /* 松开 */
            if (hold > 0 && hold < 100) {        /* 短按 <5s: 开关 */
                a1_set_power(!cfg->power);
                A1_LOG("key pressed -> power=%d", cfg->power);
                a1_apply(); cfg_dirty = 1;
            }
            hold = 0;
        }
        if (b == 0 && hold == 120) {             /* 长按 6s: 恢复出厂 */
            A1_LOG("key long press -> factory reset");
            mico_system_context_restore(a1_sys_context);
            hold = 0;
        }
        bprev = b;
        /* 每 2 个 50ms (100ms) 读一次面板, 滑条更跟手 */
        static int pdiv = 0;
        static int panel_warm = 0;   /* 上电忽略前 1.5s，防止抖动误触发 */
        if (panel_warm < 30) panel_warm++;
        if (++pdiv >= 2) {
            pdiv = 0;
            uint8_t rx[4] = {0};
            if (panel_warm >= 30 && panel_read(rx)) {
                /* 只在面板报文变化时输出诊断日志。 */
                static uint8_t prev_rx[4] = {0,0,0,0};
                bool slider_changed = prev_rx[0] != rx[0];
                if (memcmp(prev_rx, rx, 4) != 0) {
                    A1_LOG("PANEL rx=%02X %02X %02X %02X", rx[0], rx[1], rx[2], rx[3]);
                    memcpy(prev_rx, rx, 4);
                }
                int key = rx[1] & 0x01;
                if (key && !panel_key_prev) {                   /* 短按: 开/关机 */
                    a1_set_power(!cfg->power);
                    A1_LOG("PANEL power key -> power=%d", cfg->power);
                    a1_apply(); cfg_dirty = 1;
                }
                panel_key_prev = key;
                panel_wifi_key_update((rx[PANEL_WIFI_KEY_BYTE] & PANEL_WIFI_KEY_MASK) != 0,
                                      mico_rtos_get_time());
                int sl = rx[0];
                if (!key && slider_changed && sl <= 100) {
                    a1_set_manual_speed(sl, true);
                    a1_set_power(sl > 0);
                    if (sl > 0) a1_apply_fan();
                    else a1_apply();
                    cfg_dirty = 1;
                    g_panel_hold = 2;
                }
            }
        }
        a1_led_tick();
        if (++sec >= 20) {                       /* 每 1s */
            sec = 0;

            a1_fan_tick();
            a1_countdown_tick();
            if (cfg->power) cfg->total_seconds++;
            a1_filter_tick();
            if (g_panel_hold > 0) g_panel_hold--;
            a1_wifi_tick();
            a1_config_save_pending();
            a1_schedule_tick();
        }
    }
}

/* 创建面板访问与 I2C 诊断共用的互斥锁。 */
void a1_panel_init_lock(void)
{
    mico_rtos_init_mutex(&g_i2c_mux);
}

/* 启动面板轮询线程。 */
void a1_panel_start(void)
{
    mico_rtos_create_thread(NULL, MICO_APPLICATION_PRIORITY, "a1tick", a1_tick_thread, 0x600, 0);
}
