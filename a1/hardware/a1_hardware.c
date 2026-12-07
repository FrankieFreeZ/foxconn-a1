#include "core/a1_config.h"
#include "hardware/a1_hardware.h"
#include "hardware/a1_led.h"
#include "mico_board.h"

static volatile uint32_t fan_pulses = 0, fan_rpm = 0;

/* ------------------- 模式映射 ------------------- */
/* 将预设运行模式转换为风速百分比。 */
int a1_fan_preset_speed(int mode)
{
    switch (mode) {
    case 1: return 0;
    case A1_FAN_MODE_SLEEP: return 20;
    case A1_FAN_MODE_LOW: return 35;
    case 4: return 60;
    case 5: return 85;
    case 6: return 100;
    default: return -1;
    }
}

/* 获取当前模式的目标风速，手动档保留上次设置。 */
int a1_fan_target_speed(void)
{
    int speed = a1_fan_preset_speed(cfg->mode);
    if (speed < 0) speed = cfg->speed;
    if (speed < 1) return cfg->power || cfg->mode == 1 ? 50 : 0;
    return speed > 100 ? 100 : speed;
}

/* 返回实际应送给风机的风速，包含关机和锁定条件。 */
int a1_fan_output_speed(void)
{
    return cfg->power && !cfg->lock ? a1_fan_target_speed() : 0;
}

/* ------------------- 硬件 ------------------- */
/* 在测速引脚上升沿累计风机脉冲。 */
static void tacho_irq(void *arg) { (void)arg; fan_pulses++; }

/* 初始化风机输出、测速中断和按键输入。 */
void a1_hw_init(void)
{
    if (cfg->fan_en_gpio >= 0) {
        MicoGpioInitialize((mico_gpio_t)cfg->fan_en_gpio, OUTPUT_PUSH_PULL);
        MicoGpioOutputHigh((mico_gpio_t)cfg->fan_en_gpio); /* 继电器断开 */
    }
    MicoPwmInitialize((mico_pwm_t)cfg->pwm_ch, 25000, 0.0f);
    MicoPwmStop((mico_pwm_t)cfg->pwm_ch);
    /* 注意: 不在这里初始化灯环引脚(曾导致 WiFi 挂掉), 改为用户操作灯环时才初始化 */
    if (cfg->tacho_gpio >= 0) {
        MicoGpioInitialize((mico_gpio_t)cfg->tacho_gpio, INPUT_PULL_UP);
        MicoGpioEnableIRQ((mico_gpio_t)cfg->tacho_gpio, IRQ_TRIGGER_RISING_EDGE, tacho_irq, NULL);
    }
    MicoGpioInitialize(A1_BUTTON_GPIO, INPUT_PULL_UP);
}

/* 根据目标风速更新 PWM 和风机使能。 */
static void a1_fan_set(int speed)
{
    if (speed < 0) speed = 0;
    if (speed > 100) speed = 100;
    static int last_sp = -1;
    if (speed == last_sp) return;   /* 没变就不重设 PWM */
    last_sp = speed;
    /* 风机只有 PWM。若配置的“继电器”脚与灯环某一色冲突, 则跳过(避免抢脚)。 */
    bool use_en = (cfg->fan_en_gpio >= 0 && !a1_led_uses_pin(cfg->fan_en_gpio));
    if (speed == 0) {
        MicoPwmInitialize((mico_pwm_t)cfg->pwm_ch, 25000, 0.0f);
        MicoPwmStart((mico_pwm_t)cfg->pwm_ch);
        if (use_en) MicoGpioOutputHigh((mico_gpio_t)cfg->fan_en_gpio);
    } else {
        if (use_en) MicoGpioOutputLow((mico_gpio_t)cfg->fan_en_gpio);
        MicoPwmInitialize((mico_pwm_t)cfg->pwm_ch, 25000, (float)(100 - speed));
        MicoPwmStart((mico_pwm_t)cfg->pwm_ch);
    }
}
/* 更新开关状态；显式关机也熄灭独立开启的灯环。 */
void a1_set_power(bool on)
{
    if (!on && cfg->power) cfg->panel_saved_lamp = cfg->led ? 2 : 1;
    if (on && !cfg->power && (cfg->panel_saved_lamp == 1 || cfg->panel_saved_lamp == 2))
        cfg->led = cfg->panel_saved_lamp == 2;
    cfg->power = on;
    if (!on) cfg->led = 0;
}

static bool manual_speed_from_panel;

/* 归零停机时保留上次的有效风速与模式。 */
void a1_set_manual_speed(int speed, bool from_panel)
{
    if (speed > 0) {
        cfg->speed = speed;
        cfg->mode = 0;
        manual_speed_from_panel = from_panel;
    }
}

bool a1_manual_speed_from_panel(void)
{
    return cfg->mode == 0 && manual_speed_from_panel;
}

/* 睡眠保护只在风机开机时生效，停机后仍可单独开灯。 */
bool a1_sleep_active(void)
{
    return cfg->power && cfg->mode == A1_FAN_MODE_SLEEP;
}

static mico_mutex_t g_apply_mux;
/* 应用风机并统一执行睡眠熄灯。 */
void a1_apply(void)
{
    mico_rtos_lock_mutex(&g_apply_mux);
    if (a1_sleep_active()) cfg->led = 0;
    a1_fan_set(a1_fan_output_speed());
    a1_led_refresh();
    mico_rtos_unlock_mutex(&g_apply_mux);
}

/* 只更新风机(滑条用): 避免每次滑动都重发整帧灯环, 提高手感 */
void a1_apply_fan(void)
{
    mico_rtos_lock_mutex(&g_apply_mux);
    a1_fan_set(a1_fan_output_speed());
    if (cfg->led) a1_led_refresh();
    mico_rtos_unlock_mutex(&g_apply_mux);
}

/* 接收并执行指定通道的 PWM 调试命令。 */
int h_diag_pwm(httpd_request_t *req)
{
    int ch = get_int_tag(req, "ch", -1);
    int duty = get_int_tag(req, "duty", -1);
    int freq = get_int_tag(req, "freq", 25000);
    char js[128];
    if (ch < 0 || ch > 5 || duty < 0) return send_json(req, "{\"ok\":0}");
    MicoPwmInitialize((mico_pwm_t)ch, freq, (float)duty);
    MicoPwmStart((mico_pwm_t)ch);
    snprintf(js, sizeof(js), "{\"ok\":1,\"ch\":%d,\"duty\":%d,\"freq\":%d}", ch, duty, freq);
    return send_json(req, js);
}
/* 停止指定通道的调试 PWM 输出。 */
int h_diag_pwmstop(httpd_request_t *req)
{
    int ch = get_int_tag(req, "ch", -1);
    if (ch >= 0 && ch <= 5) MicoPwmStop((mico_pwm_t)ch);
    return send_json(req, "{\"ok\":1}");
}
/* 配置并设置指定 GPIO 的调试输出。 */
int h_diag_gpio(httpd_request_t *req)
{
    int pin = get_int_tag(req, "pin", -1);
    int val = get_int_tag(req, "val", -1);
    char js[96];
    if (pin < 0 || pin > 12) return send_json(req, "{\"ok\":0,\"err\":\"pin\"}");
    MicoGpioInitialize((mico_gpio_t)pin, (val == 2) ? INPUT_PULL_UP : OUTPUT_PUSH_PULL);
    if (val == 1) MicoGpioOutputHigh((mico_gpio_t)pin);
    else if (val == 0) MicoGpioOutputLow((mico_gpio_t)pin);
    snprintf(js, sizeof(js), "{\"ok\":1,\"pin\":%d,\"val\":%d}", pin, val);
    return send_json(req, js);
}

/* 读取指定 GPIO 的输入电平。 */
int h_diag_gpioread(httpd_request_t *req)
{
    int pin = get_int_tag(req, "pin", -1);
    char js[64];
    if (pin < 0 || pin > 12) return send_json(req, "{\"ok\":0}");
    MicoGpioInitialize((mico_gpio_t)pin, INPUT_PULL_UP);
    snprintf(js, sizeof(js), "{\"pin\":%d,\"val\":%d}", pin, MicoGpioInputGet((mico_gpio_t)pin));
    return send_json(req, js);
}

/* PWM 测试: 灯环很可能是 PWM 驱动的 3 路 R/G/B */
static void cli_pwm(CLI_ARGS)
{
    (void)xWriteBufferLen;
    if (argc < 2) { cmd_printf("pwm <ch 0-5> <duty 0-100> [freq] | pwm stop <ch> | pwm scan\r\n"); return; }
    if (!strcmp(argv[1], "stop") && argc >= 3) {
        int ch = atoi(argv[2]);
        if (ch >= 0 && ch <= 5) MicoPwmStop((mico_pwm_t)ch);
        cmd_printf("pwm ch%d stop\r\n", ch);
        return;
    }
    if (!strcmp(argv[1], "scan")) {
        for (int ch = 0; ch <= 5; ch++) {
            if (ch == 2) continue;               /* ch2 是风机, 跳过 */
            cmd_printf("PWM ch%d -> duty100\r\n", ch);
            MicoPwmInitialize((mico_pwm_t)ch, 25000, 100.0f); MicoPwmStart((mico_pwm_t)ch);
            mico_thread_msleep(1500);
            cmd_printf("PWM ch%d -> duty0\r\n", ch);
            MicoPwmInitialize((mico_pwm_t)ch, 25000, 0.0f); MicoPwmStart((mico_pwm_t)ch);
            mico_thread_msleep(500);
        }
        cmd_printf("PWM scan done\r\n");
        return;
    }
    int ch = atoi(argv[1]);
    int duty = (argc >= 3) ? atoi(argv[2]) : 100;
    int freq = (argc >= 4) ? atoi(argv[3]) : 25000;
    if (ch < 0 || ch > 5 || duty < 0) { cmd_printf("bad args\r\n"); return; }
    MicoPwmInitialize((mico_pwm_t)ch, freq, (float)duty); MicoPwmStart((mico_pwm_t)ch);
    cmd_printf("pwm ch%d duty=%d freq=%d\r\n", ch, duty, freq);
}
static const struct cli_command pwm_cli_cmd = {
    "pwm", "PWM test: pwm <ch> <duty> [freq] | pwm stop <ch> | pwm scan", cli_pwm
};

/* 注册 PWM 调试命令。 */
void a1_pwm_register_cli(void)
{
    cli_register_command(&pwm_cli_cmd);
}

/* 创建整机输出更新所需的互斥锁。 */
void a1_hardware_init_lock(void)
{
    mico_rtos_init_mutex(&g_apply_mux);
}

/* 按一秒内的测速脉冲计算每分钟转数。 */
void a1_fan_tick(void)
{
    static uint32_t last;
    uint32_t pulses = fan_pulses;
    fan_rpm = (uint32_t)((uint64_t)(pulses - last) * 60 / A1_TACHO_PPR);
    last = pulses;
}

/* 返回最近一次计算的风机转速。 */
uint32_t a1_fan_rpm(void)
{
    return fan_rpm;
}

/* 按上电默认关机状态应用整机配置。 */
void a1_hardware_apply_startup(void)
{
    cfg->power = 0;
    a1_apply();
}
