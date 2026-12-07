#include "core/a1_config.h"
#include "core/a1_filter.h"
#include "hardware/a1_dht11.h"
#include "hardware/a1_hardware.h"
#include "hardware/a1_led.h"
#include "network/a1_ha.h"
#include "network/a1_mqtt.h"
#include "network/a1_wifi.h"
#include <ctype.h>
#include <errno.h>
#include <limits.h>

#define A1_MQTT_STATE_INTERVAL_MS 5000U
#define HA_MS_PER_SECOND 1000U
#define HA_US_PER_MS 1000U

static char mqtt_set[64], mqtt_state[64], mqtt_avail[64], mqtt_disc[80];
static char mqtt_name[24];
static char mqtt_last_state[480];
static uint32_t mqtt_last_state_time;

/* HA 的明文 Socket 在 MQTT 给出的期限内等待数据，空闲时返回 0。 */
static int mqtt_ha_read(Network *network, unsigned char *buffer, int length, int timeout_ms)
{
    uint32_t start = mico_rtos_get_time();
    int received = 0;
    while (received < length) {
        int remaining = timeout_ms - (int)(mico_rtos_get_time() - start);
        if (remaining < 0) remaining = 0;
        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(network->my_socket, &readable);
        struct timeval wait = {
            remaining / HA_MS_PER_SECOND,
            (remaining % HA_MS_PER_SECOND) * HA_US_PER_MS
        };
        int ready = select(network->my_socket + 1, &readable, NULL, NULL, &wait);
        if (ready == 0) return received;
        if (ready < 0) {
            A1_LOG("HA MQTT select failed: rc=%d", ready);
            return MQTT_FAILURE;
        }

        int count = recv(network->my_socket, buffer + received, length - received, 0);
        if (count <= 0) {
            A1_LOG("HA MQTT socket closed: recv=%d", count);
            return MQTT_FAILURE;
        }
        received += count;
    }
    return received;
}

/* 设备状态变化时发布，并按实际经过时间定期刷新。 */
void a1_ha_publish_state(Client *client, bool force)
{
    char js[sizeof(mqtt_last_state)];
#if A1_ENABLE_DHT11
    char dht11[A1_DHT11_JSON_SIZE];
    a1_dht11_json(dht11, sizeof(dht11));
#endif
    a1_filter_status_t filter = a1_filter_status();
    a1_mqtt_command_lock();
    snprintf(js, sizeof(js),
        "{\"mac\":\"%s\",\"on\":%d,\"speed\":%d,\"mode\":%d,\"led\":%d,"
        "\"led_mode\":%d,\"led_bright\":%d,\"led_hue\":%d,\"lock\":%d,\"rpm\":%lu,"
#if A1_ENABLE_DHT11
        "\"dht11\":%s,"
#endif
        "\"filter\":%lu,\"filter_equiv\":%lu,\"filter_life\":%u,\"filter_remaining\":%lu,\"filter_percent\":%u,\"filter_migrated\":%d}",
        a1_wifi_mac(), cfg->power, a1_fan_target_speed(), cfg->mode, cfg->led,
        a1_led_mode(), cfg->led_bright, a1_led_follow_hue(), cfg->lock, (unsigned long)a1_fan_rpm(),
#if A1_ENABLE_DHT11
        dht11,
#endif
        (unsigned long)filter.runtime_seconds, (unsigned long)filter.equivalent_seconds,
        filter.rating_hours, (unsigned long)filter.remaining_seconds, filter.percent, filter.migrated);
    a1_mqtt_command_unlock();
    uint32_t now = mico_rtos_get_time();
    /* 滤芯每秒累加，等周期包上报，避免仅因计时变化而每秒发送。 */
    const char *filter_field = strstr(js, ",\"filter\":");
    size_t live_length = filter_field ? (size_t)(filter_field - js) + 1 : strlen(js);
    if (force || strncmp(js, mqtt_last_state, live_length) || now - mqtt_last_state_time >= A1_MQTT_STATE_INTERVAL_MS) {
        if (a1_mqtt_publish(client, mqtt_state, js, 0) == MQTT_SUCCESS) {
            strcpy(mqtt_last_state, js);
            mqtt_last_state_time = now;
        }
    }
}
/* 发布 Home Assistant 自动发现配置。 */
static void ha_publish_discovery(Client *client)
{
    char js[600];
    snprintf(js, sizeof(js),
      "{\"name\":\"%s\",\"uniq_id\":\"%s\",\"avty_t\":\"%s\",\"stat_t\":\"%s\","
      "\"cmd_t\":\"%s\",\"pct_cmd_t\":\"%s\",\"pct_stat_t\":\"%s\","
      "\"stat_on\":1,\"stat_off\":0,\"pl_on\":\"1\",\"pl_off\":\"0\","
      "\"pct_cmd_tpl\":\"{ \\\"mac\\\":\\\"%s\\\", \\\"speed\\\": {{ value }} }\","
      "\"pct_stat_tpl\":\"{{ value_json.speed }}\"}",
      mqtt_name, mqtt_name, mqtt_avail, mqtt_state, mqtt_set, mqtt_set, mqtt_state, a1_wifi_mac());
    a1_mqtt_publish(client, mqtt_disc, js, 1);
}
/* 从 MQTT 命令文本中提取指定整数字段。 */
static int json_int(const char *js, const char *key, int def)
{
    char pattern[32];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *p = js;
    while ((p = strstr(p, pattern)) != NULL) {
        p += strlen(pattern);
        while (isspace((unsigned char)*p)) p++;
        if (*p != ':') continue;
        p++;

        char *end;
        errno = 0;
        long value = strtol(p, &end, 10);
        if (end == p || errno == ERANGE || value < INT_MIN || value > INT_MAX) return def;
        while (isspace((unsigned char)*end)) end++;
        return (*end == ',' || *end == '}') ? (int)value : def;
    }
    return def;
}
/* 解析 MQTT 控制指令并应用配置。 */
static void ha_on_message(MessageData *md)
{
    char buf[256]; int n = md->message->payloadlen;
    if (n > (int)sizeof(buf)-1) n = sizeof(buf)-1;
    memcpy(buf, md->message->payload, n); buf[n]=0;
    a1_mqtt_command_lock();
    int v;
    int on = json_int(buf, "on", -1);
    int power = on >= 0 ? !!on : -1;
    if ((v=json_int(buf,"speed",-1))>=0 && v<=100) { a1_set_manual_speed(v, false); power=(v>0); }
    if ((v=json_int(buf,"mode",-1))>=0 && v<=6) { cfg->mode=v; power=(v>0); }
    int led = json_int(buf, "led", -1);
    int led_bright = json_int(buf, "led_bright", -1);
    if (led_bright >= 0 && led_bright <= 100) cfg->led_bright = led_bright;
    /* 同一消息包含关机与灯环指令时，关机优先。 */
    if (on == 0 || power == 0) a1_set_power(false);
    else {
        if (power > 0) a1_set_power(true);
        if (led == 0 || led == 1) cfg->led = led;
    }
    if ((v=json_int(buf,"lock",-1))>=0) { cfg->lock=v?1:0; }
    a1_apply(); cfg_dirty = 1;
    a1_mqtt_command_unlock();
}

/* 根据设备标识初始化 HA 的主题和实体名称。 */
void a1_ha_init(void)
{
    const char *a1_mac = a1_wifi_mac();
    snprintf(mqtt_name, sizeof(mqtt_name), "A1_%c%c%c%c", a1_mac[9],a1_mac[10],a1_mac[12],a1_mac[13]);
    snprintf(mqtt_set,  sizeof(mqtt_set),  "device/a1/%s/set", a1_mac);
    snprintf(mqtt_state,sizeof(mqtt_state),"device/a1/%s/state", a1_mac);
    snprintf(mqtt_avail,sizeof(mqtt_avail),"device/a1/%s/availability", a1_mac);
    snprintf(mqtt_disc, sizeof(mqtt_disc), "homeassistant/fan/%s/config", mqtt_name);
}

/* 建立 HA Broker 的明文 MQTT Socket，并安装有界读取。 */
int a1_ha_connect(Network *network, char *host, uint16_t port)
{
    int rc = NewNetwork(network, host, port, (ssl_opts){0});
    if (rc == MQTT_SUCCESS) network->mqttread = mqtt_ha_read;
    return rc;
}

/* 设置 HA 的登录信息和离线遗嘱。 */
void a1_ha_login(MQTTPacket_connectData *data, char *user, char *password)
{
    data->clientID.cstring = mqtt_name;
    data->username.cstring = user;
    data->password.cstring = password;
    data->willFlag = 1;
    data->will.topicName.cstring = mqtt_avail;
    data->will.message.cstring = "offline";
    data->will.retained = 1;
}

/* 订阅 HA 下发的设备控制主题。 */
int a1_ha_subscribe(Client *client)
{
    return MQTTSubscribe(client, mqtt_set, QOS0, ha_on_message);
}

/* 上线后发布可用状态、自动发现和首帧设备状态。 */
int a1_ha_online(Client *client)
{
    int rc = a1_mqtt_publish(client, mqtt_avail, "online", true);
    if (rc == MQTT_SUCCESS) {
        ha_publish_discovery(client);
        a1_ha_publish_state(client, true);
    }
    return rc;
}

/* 主动退出会话时通知 HA 设备离线。 */
void a1_ha_offline(Client *client)
{
    a1_mqtt_publish(client, mqtt_avail, "offline", true);
}
