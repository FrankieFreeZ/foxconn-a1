#ifndef A1_CONFIG_H
#define A1_CONFIG_H

#include "mico.h"
#include "web/ui/web_variant.generated.h"

#define A1_LOG(...) custom_log("A1", __VA_ARGS__)

#define A1_CFG_VERSION 8
#define A1_BEMFA_CA_SIZE 2048U
#define A1_BEMFA_KEY_SIZE 65U

typedef struct {
    uint32_t version;
    char     name[33];
    int      power, speed, mode, led, lock;
    int      led_mode;      /* 1 随速，7 日食，8 暖暮，9 极光；其他旧值回退到随速。 */
    int      led_hue;       /* 随速灯效的用户色相，0–359。 */
    int      led_bright;    /* 0-100 */
    uint32_t filter_seconds, total_seconds;
    char     mqtt_host[64]; uint16_t mqtt_port; char mqtt_user[32], mqtt_pass[32];
    struct { uint8_t hour, minute, repeat, action, on; } task[5];
    int8_t   pwm_ch, fan_en_gpio, tacho_gpio, led_pwm;
    /* 灯环夜灯定时: en=启用; on/off 为 时*60+分; -1 表示不用 */
    uint8_t  night_en; int16_t night_on, night_off;
    /* 追加的滤芯寿命扩展，保留旧配置字段偏移和版本。 */
    uint32_t filter_tag, filter_equivalent_seconds;
    uint16_t filter_rating_hours;
    uint8_t filter_fraction, filter_migrated;
    /* 巴法设置只在扩展标记有效时读取。 */
    uint32_t bemfa_tag;
    uint8_t bemfa_enabled;
    char bemfa_key[A1_BEMFA_KEY_SIZE];
    char bemfa_ca[A1_BEMFA_CA_SIZE];
    uint8_t panel_saved_lamp; /* 0 未记录，1 关灯，2 开灯。 */
    uint8_t mqtt_local_mode; /* HA 的持久化启停标记，旧版未使用此字节。 */
} a1_config_t;

extern system_config_t *a1_sys_context;
extern a1_config_t *cfg;
extern volatile int cfg_dirty;
extern volatile int g_panel_hold;
extern const char a1_version[];

/* 打开 MiCO 配置上下文并校正硬件通道。 */
bool a1_config_open(void);
/* 迁移旧版配置或重建默认参数。 */
void a1_config_migrate(void);
/* 延迟计时结束后提交待保存配置。 */
void a1_config_save_pending(void);

#endif
