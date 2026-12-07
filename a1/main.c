/*
 * A1 空气净化器 自定义固件
 * 平台: EMW3080B / MK3080B (MiCO)
 *
 * 未联网: 连接热点 A1_xxxx (192.168.4.1), 打开网页配置 WiFi
 * 已联网: 访问设备 IP, 打开网页控制设备
 */

#include "core/a1_config.h"
#include "core/a1_filter.h"
#include "hardware/a1_hardware.h"
#include "hardware/a1_dht11.h"
#include "web/a1_http.h"
#include "hardware/a1_led.h"
#include "network/a1_mqtt.h"
#include "hardware/a1_panel.h"
#include "core/a1_schedule.h"
#include "network/a1_wifi.h"

/* 每次发布升级包时递增版本号，网页与打包脚本共用此值。 */
#define A1_VERSION "1.21"

const char a1_version[] = A1_VERSION;

/* 按启动顺序装载配置、初始化模块并启动后台服务。 */
int main(void)
{
    if (!a1_config_open()) return -1;

    A1_LOG(">>> calling mico_system_init");
    mico_system_init(a1_sys_context);
    A1_LOG(">>> system init done");
    a1_panel_init_lock();
    a1_hardware_init_lock();
    a1_led_init_lock();
    a1_led_register_cli();
    a1_pwm_register_cli();

    A1_LOG("=== A1 firmware %s ===", a1_version);
    a1_config_migrate();
    a1_filter_init();
    a1_wifi_read_mac();
    a1_mqtt_init();
    a1_wifi_register_events();

    A1_LOG("step: hw init begin");
    a1_hw_init();
    A1_LOG("step: hw init done");
    A1_LOG("step: web start begin");
    a1_web_start();
    A1_LOG("step: web start done");
    a1_wifi_start();

    a1_hardware_apply_startup();
    a1_panel_start();
    a1_mqtt_start();
    a1_wifi_start_monitor();
#if A1_ENABLE_DHT11
    a1_dht11_start();
#endif

    A1_LOG("init done, ssid='%s'", cfg_ssid());
    return 0;
}
