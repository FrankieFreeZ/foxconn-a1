#ifndef A1_HARDWARE_H
#define A1_HARDWARE_H

#include "web/a1_http.h"

/* ------------------- 硬件配置(可按实机调整) ------------------- */
#ifndef A1_FAN_PWM
#define A1_FAN_PWM        MICO_PWM_3
#endif
#ifndef A1_FAN_ENABLE_GPIO
#define A1_FAN_ENABLE_GPIO MICO_GPIO_19
#endif
#ifndef A1_FAN_TACHO_GPIO
#define A1_FAN_TACHO_GPIO  MICO_GPIO_10
#endif
/* 转速脉冲数/转 (常见风扇 2), 用于把 tacho 脉冲换算成 RPM */
#ifndef A1_TACHO_PPR
#define A1_TACHO_PPR       2
#endif
#ifndef A1_LED_PWM
#define A1_LED_PWM         MICO_PWM_4   /* 通道3 = GPIO_13 = LED */
#endif
#define A1_BUTTON_GPIO     MICO_GPIO_23
#define A1_FAN_MODE_SLEEP   2
#define A1_FAN_MODE_LOW     3


/* 创建整机输出更新所需的互斥锁。 */
void a1_hardware_init_lock(void);
/* 初始化风机输出、测速中断和按键输入。 */
void a1_hw_init(void);
/* 按上电默认关机状态应用整机配置。 */
void a1_hardware_apply_startup(void);
/* 更新开关状态，等待调用方应用配置。 */
void a1_set_power(bool on);
void a1_set_manual_speed(int speed, bool from_panel);
bool a1_manual_speed_from_panel(void);
/* 根据整机配置同步风机和灯环状态。 */
void a1_apply(void);
/* 判断运行中是否处于必须熄灯的睡眠档。 */
bool a1_sleep_active(void);
/* 更新风机与随速灯效，供连续调速使用。 */
void a1_apply_fan(void);
/* 返回预设模式的风速百分比，手动模式返回 -1。 */
int a1_fan_preset_speed(int mode);
/* 返回当前模式的目标风速百分比。 */
int a1_fan_target_speed(void);
/* 返回考虑开关和锁定后的风机输出百分比。 */
int a1_fan_output_speed(void);
/* 按一秒内的测速脉冲计算每分钟转数。 */
void a1_fan_tick(void);
/* 返回最近一次计算的风机转速。 */
uint32_t a1_fan_rpm(void);
/* 注册 PWM 调试命令。 */
void a1_pwm_register_cli(void);

/* 接收并执行指定通道的 PWM 调试命令。 */
int h_diag_pwm(httpd_request_t *req);
/* 停止指定通道的调试 PWM 输出。 */
int h_diag_pwmstop(httpd_request_t *req);
/* 配置并设置指定 GPIO 的调试输出。 */
int h_diag_gpio(httpd_request_t *req);
/* 读取指定 GPIO 的输入电平。 */
int h_diag_gpioread(httpd_request_t *req);

#endif
