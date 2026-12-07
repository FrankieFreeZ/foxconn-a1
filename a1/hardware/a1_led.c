#include "core/a1_config.h"
#include "hardware/a1_hardware.h"
#include "hardware/a1_led.h"
#include "mico_board.h"

/* ============ 灯环 = 31 颗 WS2812 (单总线) ============
 * 数据脚 = MICO_GPIO_13。整环由固件逐颗发 WS2812 数据控制, 可开关/调色/调亮度。
 * 默认走"直接写 GPIO 输出寄存器 0x40001000 的 bit12"(见方式C), 时序用计数写。
 * 另保留 3 路 RGB(方式A)供实验, 引脚默认禁用。
 *   扫描: /api/diag/ledsweep / ledpin / ledset   (串口: led ws2scan / pin / z)
 */
#ifndef A1_LED_R_GPIO
#define A1_LED_R_GPIO -1
#endif
#ifndef A1_LED_G_GPIO
#define A1_LED_G_GPIO -1
#endif
#ifndef A1_LED_B_GPIO
#define A1_LED_B_GPIO -1
#endif
#ifndef A1_LED_WS_GPIO
#define A1_LED_WS_GPIO MICO_GPIO_13
#endif
static int g_led_r = A1_LED_R_GPIO, g_led_g = A1_LED_G_GPIO, g_led_b = A1_LED_B_GPIO;
static int g_led_ws_pin = A1_LED_WS_GPIO;     /* WS2812 单总线引脚 */
/* 默认 2=WS2812(直接寄存器通道); 1=三路RGB(引脚默认 -1 禁用, 需自行用 diag 设置)。 */
static volatile int g_led_type = 2;
static volatile int g_led_r_out = 0, g_led_g_out = 0, g_led_b_out = 0;  /* 最近一次输出(调试) */
static volatile bool g_led_pins_ready = false; /* 惰性: 只有用到灯环才初始化引脚 */
static mico_mutex_t g_led_mux;
#define LED_THRESH 40

/* 初始化指定灯环输出引脚。 */
static void led_pin_cfg(int alias)
{
    if (alias < 0 || alias >= MICO_GPIO_MAX) return;
    MicoGpioInitialize((mico_gpio_t)alias, OUTPUT_PUSH_PULL);
    MicoGpioOutputLow((mico_gpio_t)alias);
}
/* 初始化当前灯环接线所需的硬件资源。 */
static void led_hw_init(void)
{
    /* 只初始化当前方式用到的引脚, 避免碰其它可能影响系统的脚 */
    if (g_led_type == 2) {
        led_pin_cfg(g_led_ws_pin);
    } else {
        led_pin_cfg(g_led_r); led_pin_cfg(g_led_g); led_pin_cfg(g_led_b);
    }
    g_led_pins_ready = true;
}
/* 设置指定灯环通道的输出电平。 */
static void led_ch_set(int alias, int on)
{
    if (alias < 0 || alias >= MICO_GPIO_MAX) return;
    if (on) MicoGpioOutputHigh((mico_gpio_t)alias);
    else    MicoGpioOutputLow((mico_gpio_t)alias);
}
/* 将 RGB 分量输出到灯环。 */
static void led_drive(int r, int g, int b)
{
    if (!g_led_pins_ready) return;   /* 开机不动灯环引脚, 只有用到才初始化 */
    if (a1_sleep_active()) r = g = b = 0;
    mico_rtos_lock_mutex(&g_led_mux);
    led_ch_set(g_led_r, r > LED_THRESH);
    led_ch_set(g_led_g, g > LED_THRESH);
    led_ch_set(g_led_b, b > LED_THRESH);
    mico_rtos_unlock_mutex(&g_led_mux);
}

/* ---- 方式B: WS2812 单总线 (默认 GPIO_13/别名7) ---- */
#define LED_WS_NUM 32
/* 执行空指令以满足灯带发送时序。 */
static inline void led_nop(uint32_t n) { while (n--) __asm volatile("nop"); }
/* WS2812 位时序可调(用 nop 次数近似): scale 越大, 高/低电平越长。
 * T1H≈2*scale, T1L≈scale; T0H≈scale, T0L≈2*scale。用 /api/diag/wssweep 标定。 */
static volatile int g_ws_scale = 10;
/* 按灯带所需脉宽发送一位数据。 */
static inline void led_bit(int one)
{
    mico_gpio_t p = (mico_gpio_t)g_led_ws_pin;
    int s = g_ws_scale < 1 ? 1 : g_ws_scale;
    if (one) { MicoGpioOutputHigh(p); led_nop(s*2); MicoGpioOutputLow(p); led_nop(s); }
    else     { MicoGpioOutputHigh(p); led_nop(s);   MicoGpioOutputLow(p); led_nop(s*2); }
}
/* 按高位在前的顺序发送一个灯带数据字节。 */
static void ws_send_byte(uint8_t b) { for (int i = 7; i >= 0; i--) led_bit((b >> i) & 1); }
/* ---- 方式C: 快速 WS2812 —— 直接写 GPIO 输出寄存器 0x40001000, 避免函数调用开销 ---- */
#ifndef A1_GPIO_OUT_ADDR
#define A1_GPIO_OUT_ADDR 0x40001000
#endif
#define A1_GPIO_OUT (*(volatile uint32_t *)A1_GPIO_OUT_ADDR)
static volatile int g_ws2_bit = 12;      /* 实测: 0x40001000 的 bit12 = 灯环数据脚 */
/* 位时序: 用"重复写 GPIO 寄存器"卡时间。
 * 1 = 高写 g_z_h1 次 + 低写 g_z_l1 次; 0 = 高写 g_z_h0 次 + 低写 g_z_l0 次; MSB 先发。 */
static volatile int g_z_h1 = 8, g_z_l1 = 6, g_z_h0 = 2, g_z_l0 = 6;
static uint32_t g_ws_hi = 0, g_ws_lo = 0;
/* 用备用时序发送一个灯带数据字节。 */
static void ws2_send_byte(uint8_t b)
{
    for (int i = 7; i >= 0; i--) {
        if (b & (1 << i)) {
            for (volatile int k = 0; k < g_z_h1; k++) A1_GPIO_OUT = g_ws_hi;
            for (volatile int k = 0; k < g_z_l1; k++) A1_GPIO_OUT = g_ws_lo;
        } else {
            for (volatile int k = 0; k < g_z_h0; k++) A1_GPIO_OUT = g_ws_hi;
            for (volatile int k = 0; k < g_z_l0; k++) A1_GPIO_OUT = g_ws_lo;
        }
    }
}
#define A1_LED_RESET_DELAY_LOOPS 9000
#define A1_LED_PANEL_LOW_BRIGHTNESS 3
#define A1_LED_FOLLOW_SATURATION 65
#define A1_LED_FOLLOW_LIGHTNESS 72
#define A1_LED_DEFAULT_COUNT 31
#define A1_LED_MAX_COUNT 96
#define A1_LED_ECLIPSE_PERIOD_MS 12000U
#define A1_LED_ECLIPSE_ARC 22
#define A1_LED_AURORA_PERIOD_MS 18000U
#define A1_LED_AURORA_ARC 30
#define A1_LED_AURORA_DEFAULT_BRIGHTNESS 65
#define A1_LED_FOLLOW_DEFAULT_BRIGHTNESS 80
#define A1_LED_ECLIPSE_DEFAULT_BRIGHTNESS 60
#define A1_LED_DUSK_DEFAULT_BRIGHTNESS 65
#define A1_LED_DUSK_PHASE 24
#define A1_LED_TIMER_UNSET (-100000)
static volatile int g_ws_num = A1_LED_DEFAULT_COUNT;        /* 灯珠数量(运行时以实机为准调整) */
/* 默认直接发送可见灯珠，哑灯槽仅用于串口诊断。 */
static volatile int g_ws_dummy = 0;
static uint8_t g_ws_frame[A1_LED_MAX_COUNT * 3];
/* 缓存实际发送的完整帧，诊断发送会使缓存失效。 */
static uint8_t g_ws_last_frame[A1_LED_MAX_COUNT * 3];
static int g_ws_last_count = -1;
static bool g_ws_pin_ready;
/* 连续发送整帧 GRB，返回睡眠保护是否替换了原帧。 */
static bool ws2_raw(const uint8_t *data, int leds)
{
    g_ws_last_count = -1;
    if (!g_ws_pin_ready) {
        MicoGpioInitialize(MICO_GPIO_13, OUTPUT_PUSH_PULL);
        MicoGpioOutputLow(MICO_GPIO_13);
        g_ws_pin_ready = true;
    }
    uint32_t mask = 1u << g_ws2_bit;
    uint32_t irq = __get_PRIMASK();
    __disable_irq();
    A1_GPIO_OUT &= ~mask;
    __set_PRIMASK(irq);
    /* 复位低电平期间允许中断，只有写寄存器和发送位流时关中断。 */
    for (volatile int k = 0; k < A1_LED_RESET_DELAY_LOOPS; ++k) {}
    irq = __get_PRIMASK();
    __disable_irq();
    uint32_t base = A1_GPIO_OUT;
    g_ws_hi = base | mask;
    g_ws_lo = base & ~mask;
    A1_GPIO_OUT = g_ws_lo;
    if (g_ws_dummy) { ws2_send_byte(0); ws2_send_byte(0); ws2_send_byte(0); }
    static const uint8_t black[A1_LED_MAX_COUNT * 3];
    bool dark = a1_sleep_active();
    const uint8_t *bytes = dark ? black : data;
    for (int i = 0; i < leds * 3; ++i)
        ws2_send_byte(bytes[i]);
    A1_GPIO_OUT = g_ws_lo;
    __set_PRIMASK(irq);
    return dark;
}
/* 诊断命令以相同颜色点亮整圈灯珠。 */
static void ws2_flush(int r, int g, int b)
{
    mico_rtos_lock_mutex(&g_led_mux);
    int count = g_ws_num;
    if (count < 0) count = 0;
    if (count > A1_LED_MAX_COUNT) count = A1_LED_MAX_COUNT;
    for (int i = 0; i < count; i++) {
        g_ws_frame[i * 3] = (uint8_t)g;
        g_ws_frame[i * 3 + 1] = (uint8_t)r;
        g_ws_frame[i * 3 + 2] = (uint8_t)b;
    }
    ws2_raw(g_ws_frame, count);
    mico_rtos_unlock_mutex(&g_led_mux);
}

/* 扫描 0x40001000 的每个 bit, 找出对应 GPIO13 的那个(能点亮灯环的) */
static volatile int g_ws2_scan = 0;
/* 在后台逐项测试备用灯带输出。 */
static void ws2_scan_thread(mico_thread_arg_t arg)
{
    (void)arg;
    g_ws2_scan = 1;
    MicoGpioInitialize(MICO_GPIO_13, OUTPUT_PUSH_PULL);
    A1_LOG("WS2SCAN: 先开继电器(bit11)给灯环供电");
    A1_GPIO_OUT |= (1u<<11);            /* 开继电器/风机 => 灯环通电 */
    mico_thread_msleep(600);
    for (int bit = 0; bit < 32; bit++) {
        if (bit == 11) continue;          /* 跳过继电器 bit, 保持供电 */
        g_ws2_bit = bit;
        A1_LOG("WS2SCAN bit=%d", bit);
        ws2_flush(255, 0, 0);
        mico_thread_msleep(700);
        ws2_flush(0, 0, 0);
        mico_thread_msleep(200);
    }
    A1_LOG("WS2SCAN done (note which bit made the ring turn RED)");
    g_ws2_scan = 0;
    mico_rtos_delete_thread(NULL);
}

/* ---- 方式D: WS2812 用 GPIO API, 发帧期间关中断(避免 WiFi 中断打断波形) ---- */
/* 使用灯带驱动接口刷新 RGB 颜色。 */
static void ws_api_flush(int r, int g, int b)
{
    if (a1_sleep_active()) r = g = b = 0;
    mico_gpio_t p = (mico_gpio_t)g_led_ws_pin;
    if (!g_led_pins_ready) { MicoGpioInitialize(p, OUTPUT_PUSH_PULL); g_led_pins_ready = true; }
    __disable_irq();
    MicoGpioOutputLow(p); led_nop(2000);
    for (int i = 0; i < LED_WS_NUM; i++) { ws_send_byte((uint8_t)g); ws_send_byte((uint8_t)r); ws_send_byte((uint8_t)b); }
    MicoGpioOutputLow(p);
    __enable_irq();
}
/* 将给定颜色发送到 WS2812 灯带。 */
static void ws2812_flush(int r, int g, int b)
{
    if (a1_sleep_active()) r = g = b = 0;
    if (!g_led_pins_ready) return;
    if (g_led_ws_pin < 0 || g_led_ws_pin >= MICO_GPIO_MAX) return;
    mico_rtos_lock_mutex(&g_led_mux);
    mico_gpio_t p = (mico_gpio_t)g_led_ws_pin;
    MicoGpioInitialize(p, OUTPUT_PUSH_PULL);
    MicoGpioOutputLow(p);
    led_nop(9000);   /* WS2812 复位需 >50us; 之前仅~6us 导致只有第一帧生效 */
    for (int i = 0; i < LED_WS_NUM; i++) { ws_send_byte((uint8_t)g); ws_send_byte((uint8_t)r); ws_send_byte((uint8_t)b); } /* GRB */
    MicoGpioOutputLow(p);
    led_nop(9000);
    mico_rtos_unlock_mutex(&g_led_mux);
}
/* 将 HSL 颜色换算为 RGB 分量。 */
static void hsl2rgb(int h, int s, int l, int *r, int *g, int *b)
{
    h = ((h % 360) + 360) % 360;
    int c = (100 - (2*l - 100 < 0 ? -(2*l-100) : (2*l-100))) * s / 100;
    int x = c * (60 - (h % 120 - 60 < 0 ? -(h%120-60) : (h%120-60))) / 60;
    int m = l - c/2;
    int rr,gg,bb;
    if (h < 60)      { rr=c; gg=x; bb=0; }
    else if (h < 120){ rr=x; gg=c; bb=0; }
    else if (h < 180){ rr=0; gg=c; bb=x; }
    else if (h < 240){ rr=0; gg=x; bb=c; }
    else if (h < 300){ rr=x; gg=0; bb=c; }
    else             { rr=c; gg=0; bb=x; }
    *r=(rr+m)*255/100; *g=(gg+m)*255/100; *b=(bb+m)*255/100;
}
/* 随速与待机照明共用用户选择的色相。 */
int a1_led_follow_hue(void)
{
    int hue = cfg->led_hue;
    return hue >= 0 && hue < 360 ? hue : A1_LED_STANDBY_HUE;
}

/* 旧固件的跑马、呼吸等模式统一回到随速。 */
int a1_led_mode(void)
{
    int mode = cfg->led_mode;
    return mode == A1_LED_MODE_ECLIPSE || mode == A1_LED_MODE_DUSK || mode == A1_LED_MODE_AURORA ? mode : A1_LED_MODE_FOLLOW;
}

/* 以百分比相位计算一颗灯珠的主题颜色。 */
static void led_theme_rgb(int mode, int position, int phase, uint8_t *grb, int brightness)
{
    int distance = position - phase;
    if (distance < 0) distance = -distance;
    if (distance > 50) distance = 100 - distance;

    int r, g, b;
    if (mode == A1_LED_MODE_ECLIPSE) {
        int x = distance < A1_LED_ECLIPSE_ARC ?
            (A1_LED_ECLIPSE_ARC - distance) * 100 / A1_LED_ECLIPSE_ARC : 0;
        /* 两端平滑过渡，蓝灰亮弧的峰值低于满量程。 */
        int glow = x * x * (300 - 2 * x) / 10000;
        r = 3 + 59 * glow / 100;
        g = 5 + 72 * glow / 100;
        b = 9 + 87 * glow / 100;
    } else if (mode == A1_LED_MODE_AURORA) {
        int teal = distance < A1_LED_AURORA_ARC ? A1_LED_AURORA_ARC - distance : 0;
        int violet_distance = 50 - distance;
        int violet = violet_distance < A1_LED_AURORA_ARC ? A1_LED_AURORA_ARC - violet_distance : 0;
        teal = teal * teal * 100 / (A1_LED_AURORA_ARC * A1_LED_AURORA_ARC);
        violet = violet * violet * 100 / (A1_LED_AURORA_ARC * A1_LED_AURORA_ARC);
        r = 6 + (58 * teal + 122 * violet) / 100;
        g = 16 + (183 * teal + 92 * violet) / 100;
        b = 28 + (145 * teal + 188 * violet) / 100;
    } else {
        int glow = 100 - distance * 2;
        r = 100 + 140 * glow / 100;
        g = 23 + 78 * glow / 100;
        b = 2 + 19 * glow / 100;
    }
    grb[0] = (uint8_t)(g * brightness / 100);
    grb[1] = (uint8_t)(r * brightness / 100);
    grb[2] = (uint8_t)(b * brightness / 100);
}

/* 判断灯效是否需要周期推进。 */
static bool led_mode_animated(int mode)
{
    return mode == A1_LED_MODE_ECLIPSE || mode == A1_LED_MODE_AURORA;
}

/* 统一渲染随速和主题灯效，只有完整帧发生变化才输出。 */
static void led_refresh(bool animation_only)
{
    mico_rtos_lock_mutex(&g_led_mux);
    const int mode = a1_led_mode();
    const bool animated = led_mode_animated(mode);
    const bool ws2812 = g_led_type == 2;
    const int speed = a1_fan_output_speed();
    const bool follow = ws2812 && mode == A1_LED_MODE_FOLLOW;
    const bool enabled = cfg->led && !a1_sleep_active() && (follow || speed > 0 || !cfg->power);
    int brightness = cfg->led_bright;
    if (brightness < 0) brightness = 0;
    if (brightness > 100) brightness = 100;
    if (brightness > 0 && speed > 0 && a1_manual_speed_from_panel() &&
        speed <= a1_fan_preset_speed(A1_FAN_MODE_SLEEP))
        brightness = A1_LED_PANEL_LOW_BRIGHTNESS;

    if (animation_only && (!enabled || !brightness || !ws2812 || !animated)) {
        mico_rtos_unlock_mutex(&g_led_mux);
        return;
    }

    int r = 0, g = 0, b = 0;
    if (enabled && (mode == A1_LED_MODE_FOLLOW || !ws2812)) {
        hsl2rgb(a1_led_follow_hue(), ws2812 ? A1_LED_FOLLOW_SATURATION : 100,
                ws2812 ? A1_LED_FOLLOW_LIGHTNESS : 50, &r, &g, &b);
        r = r * brightness / 100;
        g = g * brightness / 100;
        b = b * brightness / 100;
    }
    if (!ws2812) {
        g_ws_last_count = -1;
        g_led_r_out = r; g_led_g_out = g; g_led_b_out = b;
        mico_rtos_unlock_mutex(&g_led_mux);
        led_drive(r, g, b);
        return;
    }

    int count = g_ws_num;
    if (count < 1) count = 1;
    if (count > A1_LED_MAX_COUNT) count = A1_LED_MAX_COUNT;
    /* 随速灯效显示目标风速，风机停转时也保留该设定。 */
    int lit = follow ? (count * a1_fan_target_speed() + 99) / 100 : count;
    uint32_t period = mode == A1_LED_MODE_ECLIPSE ? A1_LED_ECLIPSE_PERIOD_MS : A1_LED_AURORA_PERIOD_MS;
    int phase = animated ? (int)((mico_rtos_get_time() % period) * 100 / period) : A1_LED_DUSK_PHASE;

    for (int i = 0; i < count; ++i) {
        uint8_t *pixel = &g_ws_frame[i * 3];
        if (enabled && mode != A1_LED_MODE_FOLLOW)
            led_theme_rgb(mode, i * 100 / count, phase, pixel, brightness);
        else {
            pixel[0] = i < lit ? g : 0;
            pixel[1] = i < lit ? r : 0;
            pixel[2] = i < lit ? b : 0;
        }
    }
    if (a1_sleep_active()) memset(g_ws_frame, 0, count * 3);
    if (count != g_ws_last_count || memcmp(g_ws_frame, g_ws_last_frame, count * 3) != 0) {
        if (ws2_raw(g_ws_frame, count)) memset(g_ws_frame, 0, count * 3);
        memcpy(g_ws_last_frame, g_ws_frame, count * 3);
        g_ws_last_count = count;
    }
    g_led_g_out = g_ws_frame[0];
    g_led_r_out = g_ws_frame[1];
    g_led_b_out = g_ws_frame[2];
    mico_rtos_unlock_mutex(&g_led_mux);
}

/* 应用当前灯环状态。 */
void a1_led_refresh(void)
{
    led_refresh(false);
}

/* 复用面板周期推进动态主题。 */
void a1_led_tick(void)
{
    led_refresh(true);
}

/* 返回切换灯效时应用的默认亮度。 */
static int led_mode_default_brightness(int mode)
{
    switch (mode) {
    case A1_LED_MODE_ECLIPSE: return A1_LED_ECLIPSE_DEFAULT_BRIGHTNESS;
    case A1_LED_MODE_DUSK: return A1_LED_DUSK_DEFAULT_BRIGHTNESS;
    case A1_LED_MODE_AURORA: return A1_LED_AURORA_DEFAULT_BRIGHTNESS;
    default: return A1_LED_FOLLOW_DEFAULT_BRIGHTNESS;
    }
}

/* 切换灯效时同步应用对应的默认亮度。 */
static void led_select_mode(int mode)
{
    if (mode == a1_led_mode()) return;
    cfg->led_mode = mode;
    cfg->led_bright = led_mode_default_brightness(mode);
}

/* 面板短按从当前灯效继续循环，睡眠档始终熄灯。 */
void a1_led_cycle_mode(void)
{
    if (a1_sleep_active()) return;

    int mode = A1_LED_MODE_FOLLOW;
    if (cfg->led) {
        switch (a1_led_mode()) {
        case A1_LED_MODE_FOLLOW: mode = A1_LED_MODE_ECLIPSE; break;
        case A1_LED_MODE_ECLIPSE: mode = A1_LED_MODE_DUSK; break;
        case A1_LED_MODE_DUSK: mode = A1_LED_MODE_AURORA; break;
        case A1_LED_MODE_AURORA: mode = 0; break;
        }
    }
    if (mode) led_select_mode(mode);
    cfg->led = mode != 0;
    a1_apply();
    cfg_dirty = 1;
}

/* 处理网页灯环参数设置，显式亮度覆盖模式默认值。 */
int h_led(httpd_request_t *req)
{
    int enabled = get_int_tag(req, "value", -1);
    if (enabled == 0 || enabled == 1) cfg->led = enabled;

    int mode = get_int_tag(req, "mode", -1);
    if (mode == A1_LED_MODE_FOLLOW || mode == A1_LED_MODE_ECLIPSE ||
        mode == A1_LED_MODE_DUSK || mode == A1_LED_MODE_AURORA)
        led_select_mode(mode);

    int hue = get_int_tag(req, "hue", -1);
    if (hue >= 0 && hue < 360) cfg->led_hue = hue;
    int brightness = get_int_tag(req, "bright", -1);
    if (brightness >= 0 && brightness <= 100) cfg->led_bright = brightness;
    int type = get_int_tag(req, "type", -1);
    if (type >= 0 && type <= 2) g_led_type = type;

    int night_enabled = get_int_tag(req, "night", -1);
    if (night_enabled >= 0) cfg->night_en = night_enabled != 0;
    int night_on = get_int_tag(req, "n_on", A1_LED_TIMER_UNSET);
    if (night_on > A1_LED_TIMER_UNSET) cfg->night_on = (int16_t)night_on;
    int night_off = get_int_tag(req, "n_off", A1_LED_TIMER_UNSET);
    if (night_off > A1_LED_TIMER_UNSET) cfg->night_off = (int16_t)night_off;
    if (g_led_type != 2) led_hw_init();
    a1_apply();
    cfg_dirty = 1;
    return h_status(req);
}

/* ---------------- 灯环 R/G/B 引脚诊断 ---------------- */
static volatile int g_led_sweep = 0;
/* 在后台轮询测试灯环通道。 */
static void led_sweep_thread(mico_thread_arg_t arg)
{
    (void)arg;
    g_led_sweep = 1;
    for (int a = 0; a < MICO_GPIO_MAX; a++) {
        MicoGpioInitialize((mico_gpio_t)a, OUTPUT_PUSH_PULL);
        MicoGpioOutputHigh((mico_gpio_t)a);
        A1_LOG("LEDSWEEP alias=%d ON", a);
        mico_thread_msleep(1200);
        MicoGpioOutputLow((mico_gpio_t)a);
        mico_thread_msleep(300);
    }
    g_led_sweep = 0;
    A1_LOG("LEDSWEEP done");
    led_hw_init();
    mico_rtos_delete_thread(NULL);
}
/* 设置灯环诊断使用的引脚。 */
int h_diag_ledpin(httpd_request_t *req)
{
    int pin = get_int_tag(req, "pin", -1);
    int val = get_int_tag(req, "val", -1);
    if (pin < 0 || pin >= MICO_GPIO_MAX) return send_json(req, "{\"ok\":0,\"err\":\"pin\"}");
    MicoGpioInitialize((mico_gpio_t)pin, OUTPUT_PUSH_PULL);
    if (val == 1) MicoGpioOutputHigh((mico_gpio_t)pin);
    else if (val == 0) MicoGpioOutputLow((mico_gpio_t)pin);
    return send_json(req, "{\"ok\":1}");
}
/* 按请求指定的颜色测试灯环通道。 */
int h_diag_ledset(httpd_request_t *req)
{
    int r = get_int_tag(req, "r", -1), g = get_int_tag(req, "g", -1), b = get_int_tag(req, "b", -1);
    int ws = get_int_tag(req, "ws", -1), ty = get_int_tag(req, "type", -1);
    mico_rtos_lock_mutex(&g_led_mux);
    if (r >= 0 && r < MICO_GPIO_MAX) g_led_r = r;
    if (g >= 0 && g < MICO_GPIO_MAX) g_led_g = g;
    if (b >= 0 && b < MICO_GPIO_MAX) g_led_b = b;
    if (ws >= 0 && ws < MICO_GPIO_MAX) g_led_ws_pin = ws;
    if (ty >= 0 && ty <= 2) g_led_type = ty;
    led_hw_init();
    mico_rtos_unlock_mutex(&g_led_mux);
    a1_led_refresh();
    char js[128]; snprintf(js, sizeof(js),
        "{\"ok\":1,\"type\":%d,\"r\":%d,\"g\":%d,\"b\":%d,\"ws\":%d}",
        g_led_type, g_led_r, g_led_g, g_led_b, g_led_ws_pin);
    return send_json(req, js);
}
/* 启动灯环通道扫描测试。 */
int h_diag_ledsweep(httpd_request_t *req)
{
    if (!g_led_sweep)
        mico_rtos_create_thread(NULL, MICO_APPLICATION_PRIORITY, "ledsweep",
                                led_sweep_thread, 0x600, 0);
    return send_json(req, "{\"ok\":1,\"note\":\"watch ring+serial; alias 0..12 each 1.2s\"}");
}

/* WS2812 位时序标定: 递增 scale, 每档把前 8 颗点亮为红; 看哪档能点亮 */
static volatile int g_ws_sweep = 0;
/* 在后台扫描 WS2812 输出引脚。 */
static void ws_sweep_thread(mico_thread_arg_t arg)
{
    (void)arg;
    g_ws_sweep = 1;
    static const int scales[] = {2,4,6,8,10,12,16,20,26,32,40,50,64,80};
    for (int i = 0; i < (int)(sizeof(scales)/sizeof(scales[0])); i++) {
        g_ws_scale = scales[i];
        A1_LOG("WSSWEEP scale=%d", g_ws_scale);
        mico_rtos_lock_mutex(&g_led_mux);
        mico_gpio_t p = (mico_gpio_t)g_led_ws_pin;
        MicoGpioInitialize(p, OUTPUT_PUSH_PULL);
        MicoGpioOutputLow(p);
        led_nop(9000);
        for (int k = 0; k < LED_WS_NUM; k++) {
            int on = (k < 8);
            ws_send_byte(0); ws_send_byte(on ? 255 : 0); ws_send_byte(0);  /* GRB -> 红 */
        }
        MicoGpioOutputLow(p);
        led_nop(9000);
        mico_rtos_unlock_mutex(&g_led_mux);
        mico_thread_msleep(1200);
    }
    g_ws_sweep = 0;
    A1_LOG("WSSWEEP done");
    mico_rtos_delete_thread(NULL);
}
/* 启动 WS2812 输出扫描测试。 */
int h_diag_wssweep(httpd_request_t *req)
{
    if (!g_ws_sweep)
        mico_rtos_create_thread(NULL, MICO_APPLICATION_PRIORITY, "wssweep",
                                ws_sweep_thread, 0x600, 0);
    return send_json(req, "{\"ok\":1,\"note\":\"看灯环: 哪一档前几颗亮红, 记下该档 scale(串口也有打印)\"}");
}
/* 处理 WS2812 的指定引脚和颜色测试。 */
int h_diag_wsset(httpd_request_t *req)
{
    int s = get_int_tag(req, "scale", -1);
    if (s > 0) g_ws_scale = s;
    char js[64]; snprintf(js, sizeof(js), "{\"ok\":1,\"scale\":%d}", g_ws_scale);
    return send_json(req, js);
}

/* 一键自动测试: 遍历所有可能的灯环控制方式, 每步打印 AUTO STEP n, 观察灯环哪步变化 */
static volatile int g_auto_run = 0;
/* 在后台运行灯环自动诊断。 */
static void led_auto_thread(mico_thread_arg_t arg)
{
    (void)arg;
    g_auto_run = 1;
    static const int pins[] = {0,1,2,3,4,5,6,7,8,9,10,11,12};
    static const char *pname[] = {"GPIO1","GPIO2","GPIO7","GPIO8","GPIO9","GPIO10",
                                  "GPIO12","GPIO13","GPIO14","GPIO19","GPIO21","GPIO22","GPIO23"};
    int idx = 0, n = (int)(sizeof(pins)/sizeof(pins[0]));
    A1_LOG("AUTO start: watch the ring, note the STEP number when it changes");
    /* STEP 0: 全部候选脚拉低 */
    for (int i = 0; i < n; i++) { MicoGpioInitialize((mico_gpio_t)pins[i], OUTPUT_PUSH_PULL); MicoGpioOutputLow((mico_gpio_t)pins[i]); }
    A1_LOG("AUTO STEP 0: all candidate pins LOW"); mico_thread_msleep(2000);
    /* 每个脚单独拉高再拉低 */
    for (int i = 0; i < n; i++) {
        idx++;
        A1_LOG("AUTO STEP %d: alias %d (%s) HIGH", idx, pins[i], pname[i]);
        MicoGpioInitialize((mico_gpio_t)pins[i], OUTPUT_PUSH_PULL);
        MicoGpioOutputHigh((mico_gpio_t)pins[i]);
        mico_thread_msleep(1400);
        MicoGpioOutputLow((mico_gpio_t)pins[i]);
        mico_thread_msleep(300);
    }
    /* 3 路组合: 假设 9/10/11 = R/G/B */
    { static const int cb[6][3] = {{1,0,0},{0,1,0},{0,0,1},{1,1,0},{0,1,1},{1,1,1}};
      static const char *nm[6] = {"R(9)","G(10)","B(11)","R+G","G+B","R+G+B"};
      for (int c = 0; c < 6; c++) {
          idx++;
          A1_LOG("AUTO STEP %d: 3ch %s on pins 9/10/11", idx, nm[c]);
          MicoGpioInitialize((mico_gpio_t)9, OUTPUT_PUSH_PULL);
          MicoGpioInitialize((mico_gpio_t)10, OUTPUT_PUSH_PULL);
          MicoGpioInitialize((mico_gpio_t)11, OUTPUT_PUSH_PULL);
          if (cb[c][0]) MicoGpioOutputHigh((mico_gpio_t)9); else MicoGpioOutputLow((mico_gpio_t)9);
          if (cb[c][1]) MicoGpioOutputHigh((mico_gpio_t)10); else MicoGpioOutputLow((mico_gpio_t)10);
          if (cb[c][2]) MicoGpioOutputHigh((mico_gpio_t)11); else MicoGpioOutputLow((mico_gpio_t)11);
          mico_thread_msleep(1500);
      }
      MicoGpioOutputLow((mico_gpio_t)9); MicoGpioOutputLow((mico_gpio_t)10); MicoGpioOutputLow((mico_gpio_t)11);
    }
    /* WS2812: pin7, 几种时序 */
    g_led_type = 2; g_led_ws_pin = 7; led_hw_init();
    { static const int sc[] = {6,10,20,40};
      for (int s = 0; s < 4; s++) {
          idx++;
          g_ws_scale = sc[s];
          A1_LOG("AUTO STEP %d: WS2812 red scale=%d on pin7", idx, g_ws_scale);
          ws2812_flush(255, 0, 0);
          mico_thread_msleep(2000);
          ws2812_flush(0, 0, 0);
      }
    }
    /* 快速寄存器路径只测一轮，实际时序由 g_z_* 控制。 */
    A1_LOG("AUTO STEP %d: WS2812-FAST red bit=%d", ++idx, g_ws2_bit);
    ws2_flush(255, 0, 0);
    mico_thread_msleep(2000);
    ws2_flush(0, 0, 0);
    /* WS2812 via GPIO API, 关中断 */
    { static const int sc[] = {4,8,12,16,24,32};
      for (int s = 0; s < 6; s++) {
          idx++;
          g_ws_scale = sc[s];
          A1_LOG("AUTO STEP %d: WS2812-API(irq-off) red scale=%d", idx, g_ws_scale);
          ws_api_flush(255, 0, 0);
          mico_thread_msleep(2000);
          ws_api_flush(0, 0, 0);
      }
    }
    A1_LOG("AUTO DONE: report which STEPs changed the ring");
    g_auto_run = 0;
    mico_rtos_delete_thread(NULL);
}
/* 启动灯环自动诊断。 */
int h_diag_autotest(httpd_request_t *req)
{
    if (!g_auto_run)
        mico_rtos_create_thread(NULL, MICO_APPLICATION_PRIORITY, "autotest",
                                led_auto_thread, 0x800, 0);
    return send_json(req, "{\"ok\":1,\"note\":\"看灯环+串口AUTO STEP n, 哪步变化记下来\"}");
}

/* ---------------- 串口 CLI 测试命令: led ... ---------------- */
/* 处理串口命令行的灯环调试请求。 */
static void cli_led(CLI_ARGS)
{
    (void)xWriteBufferLen;
    if (argc < 2) { cmd_printf("led <on|off|type N|bright N|scale N|test|wssweep|status>\r\n"); return; }
    const char *c = argv[1];
    if (!strcmp(c, "on")) {
        cfg->led = 1; led_hw_init(); a1_apply(); cfg_dirty = 1;
        cmd_printf("led on (type=%d)\r\n", g_led_type);
    } else if (!strcmp(c, "off")) {
        cfg->led = 0; led_hw_init(); a1_apply(); cfg_dirty = 1;
        cmd_printf("led off\r\n");
    } else if (!strcmp(c, "type") && argc >= 3) {
        g_led_type = atoi(argv[2]); led_hw_init(); a1_apply();
        cmd_printf("type=%d\r\n", g_led_type);
    } else if (!strcmp(c, "bright") && argc >= 3) {
        cfg->led_bright = atoi(argv[2]); cfg->led = 1; led_hw_init(); a1_apply();
        cmd_printf("bright=%d\r\n", cfg->led_bright);
    } else if (!strcmp(c, "scale") && argc >= 3) {
        g_ws_scale = atoi(argv[2]);
        cmd_printf("ws_scale=%d (再 led test 看是否变红)\r\n", g_ws_scale);
    } else if (!strcmp(c, "test")) {
        led_hw_init(); ws2812_flush(255, 0, 0);
        cmd_printf("sent r=255 g=0 b=0 (type=%d scale=%d)\r\n", g_led_type, g_ws_scale);
    } else if (!strcmp(c, "wssweep")) {
        if (!g_ws_sweep)
            mico_rtos_create_thread(NULL, MICO_APPLICATION_PRIORITY, "wssweep",
                                    ws_sweep_thread, 0x600, 0);
        cmd_printf("wssweep started\r\n");
    } else if (!strcmp(c, "pin") && argc >= 4) {
        int pa = atoi(argv[2]), pv = atoi(argv[3]);
        if (pa >= 0 && pa < MICO_GPIO_MAX) {
            MicoGpioInitialize((mico_gpio_t)pa, OUTPUT_PUSH_PULL);
            if (pv) MicoGpioOutputHigh((mico_gpio_t)pa);
            else    MicoGpioOutputLow((mico_gpio_t)pa);
            cmd_printf("pin alias=%d -> %d\r\n", pa, pv ? 1 : 0);
        } else cmd_printf("bad pin (0..%d)\r\n", MICO_GPIO_MAX - 1);
    } else if (!strcmp(c, "psw")) {
        if (!g_led_sweep)
            mico_rtos_create_thread(NULL, MICO_APPLICATION_PRIORITY, "ledsweep",
                                    led_sweep_thread, 0x600, 0);
        cmd_printf("pin sweep alias 0..%d (each 1.2s, watch ring)\r\n", MICO_GPIO_MAX - 1);
    } else if (!strcmp(c, "ws2")) {
        /* 同时接受旧脚本的占位参数：led ws2 <unused> <bit>。 */
        if (argc >= 3) {
            int bit = atoi(argv[argc >= 4 ? 3 : 2]);
            if (bit < 0 || bit >= 32) {
                cmd_printf("ws2 bit must be 0..31\r\n");
                return;
            }
            g_ws2_bit = bit;
        }
        ws2_flush(255, 0, 0);
        cmd_printf("ws2 red sent (fast reg), bit=%d\r\n", g_ws2_bit);
    } else if (!strcmp(c, "z") && argc >= 6) {
        g_z_h1 = atoi(argv[2]); g_z_l1 = atoi(argv[3]); g_z_h0 = atoi(argv[4]); g_z_l0 = atoi(argv[5]);
        ws2_flush(255, 0, 0);
        cmd_printf("z: 1=高%d低%d  0=高%d低%d (发红帧)\r\n", g_z_h1, g_z_l1, g_z_h0, g_z_l0);
    } else if (!strcmp(c, "dummy") && argc >= 3) {
        g_ws_dummy = atoi(argv[2]) ? 1 : 0;
        ws2_flush(255, 0, 0);
        cmd_printf("dummy=%d (发红帧看看)\r\n", g_ws_dummy);
    } else if (!strcmp(c, "count") && argc >= 3) {
        g_ws_num = atoi(argv[2]);
        cmd_printf("led count = %d\r\n", g_ws_num);
    } else if (!strcmp(c, "walk")) {
        int n = g_ws_num; if (n < 1) n = 1; if (n > A1_LED_MAX_COUNT) n = A1_LED_MAX_COUNT;
        for (int i = 0; i <= n; i++) {              /* 走到 n, 看第0颗和第n颗是否重合 */
            mico_rtos_lock_mutex(&g_led_mux);
            for (int k = 0; k < n; k++) { g_ws_frame[k*3]=0; g_ws_frame[k*3+1]=0; g_ws_frame[k*3+2]=0; }
            if (i < n) { g_ws_frame[i*3]=0; g_ws_frame[i*3+1]=255; g_ws_frame[i*3+2]=0; } /* 红 */
            ws2_raw(g_ws_frame, n);
            mico_rtos_unlock_mutex(&g_led_mux);
            cmd_printf("walk LED=%d\r\n", i);
            mico_thread_msleep(1000);   /* 1 秒一颗, 便于数 */
        }
        ws2_flush(0, 0, 0);
        cmd_printf("walk done\r\n");
    } else if (!strcmp(c, "ws2scan")) {
        if (!g_ws2_scan)
            mico_rtos_create_thread(NULL, MICO_APPLICATION_PRIORITY, "ws2scan",
                                    ws2_scan_thread, 0x600, 0);
        cmd_printf("ws2scan started: 0x40001000 bit0..31, watch ring\r\n");
    } else if (!strcmp(c, "zbuf")) {
        /* 往 32 字 RGB 缓冲区写颜色, 验证内核/硬件是否在轮询它 */
        int r = (argc >= 5) ? atoi(argv[2]) : 0;
        int g = (argc >= 5) ? atoi(argv[3]) : 0;
        int b = (argc >= 5) ? atoi(argv[4]) : 0;
        uint32_t addr = (argc >= 6) ? (uint32_t)strtoul(argv[5], NULL, 0) : 0x10030320u;
        volatile uint32_t *buf = (volatile uint32_t *)addr;
        uint32_t col = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        for (int i = 0; i < 32; i++) buf[i] = col;
        cmd_printf("zbuf: 32x0x%06lx -> 0x%08lx\r\n", (unsigned long)col, (unsigned long)addr);
    } else if (!strcmp(c, "zbufw")) {
        /* 按 0x00RRGGBB 之外的常见 WS2812 打包(GRB) 再写一次 */
        int r = (argc >= 5) ? atoi(argv[2]) : 0;
        int g = (argc >= 5) ? atoi(argv[3]) : 0;
        int b = (argc >= 5) ? atoi(argv[4]) : 0;
        volatile uint32_t *buf = (volatile uint32_t *)0x10030320u;
        uint32_t col = ((uint32_t)g << 16) | ((uint32_t)r << 8) | (uint32_t)b;  /* GRB */
        for (int i = 0; i < 32; i++) buf[i] = col;
        cmd_printf("zbufw(GRB): 32x0x%06lx\r\n", (unsigned long)col);
    } else if (!strcmp(c, "ws3")) {
        if (argc >= 3) g_ws_scale = atoi(argv[2]);
        ws_api_flush(255, 0, 0);
        cmd_printf("ws3 red sent (GPIO API, irq-off), scale=%d\r\n", g_ws_scale);
    } else if (!strcmp(c, "auto")) {
        if (!g_auto_run)
            mico_rtos_create_thread(NULL, MICO_APPLICATION_PRIORITY, "autotest",
                                    led_auto_thread, 0x800, 0);
        cmd_printf("AUTO test started: watch ring, note STEP number\r\n");
    } else if (!strcmp(c, "status")) {
        cmd_printf("type=%d led=%d hue=%d bright=%d scale=%d r=%d g=%d b=%d ws=%d\r\n",
                   g_led_type, cfg->led, a1_led_follow_hue(), cfg->led_bright,
                   g_ws_scale, g_led_r, g_led_g, g_led_b, g_led_ws_pin);
    } else {
        cmd_printf("?\r\n");
    }
}
static const struct cli_command led_cli_cmd = {
    "led", "LED test: auto|on|off|zbuf r g b [addr]|ws2scan|ws2|ws3 [s]|type N|z h1 l1 h0 l0|t a b c d|count N|walk|pin N V|psw|status", cli_led
};

/* 检查 GPIO 是否属于灯环输出。 */
bool a1_led_uses_pin(int p)
{
    if (p < 0) return false;
    if (g_led_type == 2) return (p == g_led_ws_pin);           /* 只有 WS 数据脚 */
    return (p == g_led_r || p == g_led_g || p == g_led_b);      /* 三路脚 */
}

/* 初始化灯环发送互斥锁。 */
void a1_led_init_lock(void)
{
    mico_rtos_init_mutex(&g_led_mux);
}

/* 注册灯环调试命令。 */
void a1_led_register_cli(void)
{
    cli_register_command(&led_cli_cmd);
}

/* 返回灯环诊断状态供状态接口使用。 */
a1_led_status_t a1_led_status(void)
{
    return (a1_led_status_t){
        .type = g_led_type, .red_pin = g_led_r, .green_pin = g_led_g,
        .blue_pin = g_led_b, .ws_pin = g_led_ws_pin, .red = g_led_r_out,
        .green = g_led_g_out, .blue = g_led_b_out, .scale = g_ws_scale,
    };
}
