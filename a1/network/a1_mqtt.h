#ifndef A1_MQTT_H
#define A1_MQTT_H

#include "web/a1_http.h"
#include "MQTTClient.h"

/* 根据设备标识初始化 MQTT 主题。 */
void a1_mqtt_init(void);
/* 启动 MQTT 后台线程。 */
void a1_mqtt_start(void);
/* 读取 MQTT 状态或保存 Broker 配置。 */
int h_mqtt(httpd_request_t *req);


/* 两路服务共享的控制锁及 QoS 0 发布接口。 */
void a1_mqtt_command_lock(void);
void a1_mqtt_command_unlock(void);
int a1_mqtt_publish(Client *client, const char *topic, const char *payload, bool retain);

#endif
