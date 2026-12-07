#include "core/a1_config.h"
#include "hardware/a1_hardware.h"
#include "hardware/a1_led.h"

system_config_t *a1_sys_context = NULL;
a1_config_t      *cfg = NULL;
volatile int      cfg_dirty = 0;   /* 延迟落盘: 频繁操作不每次都写flash */
volatile int      g_panel_hold = 0; /* 滑条操作后延迟落盘, 避免滑动时写flash卡顿 */
static void cfg_save_now(void) { mico_system_context_update(a1_sys_context); cfg_dirty = 0; }

/* 为 MiCO 恢复出厂配置写入 A1 默认参数。 */
void appRestoreDefault_callback(void * const user_config_data, uint32_t size)
{
    (void)size;
    a1_config_t *u = (a1_config_t *)user_config_data;
    memset(u, 0, sizeof(*u));
    u->version = A1_CFG_VERSION;
    strncpy(u->name, "A1", sizeof(u->name) - 1);
    u->led = 0; u->led_mode = A1_LED_MODE_FOLLOW; u->led_hue = A1_LED_STANDBY_HUE; u->led_bright = 80;
    u->night_en = 0; u->night_on = -1; u->night_off = -1;
    u->mqtt_port = 1883;
    u->pwm_ch = A1_FAN_PWM; u->fan_en_gpio = A1_FAN_ENABLE_GPIO;
    u->tacho_gpio = A1_FAN_TACHO_GPIO; u->led_pwm = A1_LED_PWM;
}

/* 打开 MiCO 配置上下文并校正硬件通道。 */
bool a1_config_open(void)
{
    A1_LOG(">>> main entry");
    a1_sys_context = mico_system_context_init(sizeof(a1_config_t));
    A1_LOG(">>> context init done");
    cfg = (a1_config_t *)((system_context_t *)a1_sys_context)->user_config_data;
    if (cfg == NULL) return false;
    /* 限制旧配置中的硬件通道取值。 */
    if (cfg->pwm_ch < 0 || cfg->pwm_ch > 5) cfg->pwm_ch = A1_FAN_PWM;
    if (cfg->led_pwm < 0 || cfg->led_pwm > 5) cfg->led_pwm = A1_LED_PWM;
    if (cfg->fan_en_gpio < 0 || cfg->fan_en_gpio > 12) cfg->fan_en_gpio = A1_FAN_ENABLE_GPIO;
    return true;
}

/* 迁移旧版配置或重建默认参数。 */
void a1_config_migrate(void)
{
    if (cfg->version == 7) {
        /* 7 -> 8: 灯环默认关闭(其余配置保留) */
        A1_LOG("cfg migrate 7->8: led default off");
        cfg->led = 0;
        cfg->version = A1_CFG_VERSION;
        mico_system_context_update(a1_sys_context);
    } else if (cfg->version != A1_CFG_VERSION) {
        A1_LOG("cfg version mismatch, defaults");
        appRestoreDefault_callback(cfg, sizeof(a1_config_t));
        mico_system_context_update(a1_sys_context);
    }
    A1_LOG("step: cfg ok");
}

/* 延迟计时结束后提交待保存配置。 */
void a1_config_save_pending(void)
{
    if (cfg_dirty && g_panel_hold == 0) cfg_save_now();
}
