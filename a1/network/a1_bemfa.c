#include "core/a1_config.h"
#include "hardware/a1_hardware.h"
#include "network/a1_bemfa.h"
#include "network/a1_mqtt.h"
#include <time.h>

/* 小爱档位码 0–4 对应设备睡眠至极速预设。 */
#define BEMFA_FIRST_GEAR 0
#define BEMFA_LAST_GEAR 4
#define BEMFA_MS_PER_SECOND 1000
#define BEMFA_US_PER_MS 1000

/* 巴法默认信任锚。已保存的自定义 CA 优先。 */
static const char bemfa_default_ca[] =
    "-----BEGIN CERTIFICATE-----\n"
    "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\n"
    "-----END CERTIFICATE-----\n";

/* TLS 输入缓冲区预留一个 PEM 结尾换行。 */
static char bemfa_connection_ca[A1_BEMFA_CA_SIZE + 1];
_Static_assert(sizeof(bemfa_default_ca) <= A1_BEMFA_CA_SIZE,
               "Bemfa default CA exceeds the supported PEM size");
static char bemfa_last_state[A1_BEMFA_STATE_SIZE];

/* 保存本次握手用的 CA 快照，自定义证书优先。 */
void a1_bemfa_prepare_ca(const char *configured_ca)
{
    const char *ca = configured_ca[0] ? configured_ca : bemfa_default_ca;
    size_t length = strlen(ca);
    memcpy(bemfa_connection_ca, ca, length);
    if (length && ca[length - 1] != '\n') bemfa_connection_ca[length++] = '\n';
    bemfa_connection_ca[length] = 0;
}

/* 在 MQTT 读期限内等待 TLS 数据，空闲超时返回 0 以继续心跳。 */
static int bemfa_tls_read(Network *network, unsigned char *buffer, int length, int timeout_ms)
{
    uint32_t start = mico_rtos_get_time();
    int received = 0;
    while (received < length) {
        if (ssl_pending(network->ssl) <= 0) {
            int remaining = timeout_ms - (int)(mico_rtos_get_time() - start);
            if (remaining <= 0) return received;
            fd_set readable;
            FD_ZERO(&readable);
            FD_SET(network->my_socket, &readable);
            struct timeval wait = {
                remaining / BEMFA_MS_PER_SECOND,
                (remaining % BEMFA_MS_PER_SECOND) * BEMFA_US_PER_MS
            };
            int ready = select(network->my_socket + 1, &readable, NULL, NULL, &wait);
            if (ready == 0) return received;
            if (ready < 0) {
                A1_LOG("Bemfa TLS select failed: rc=%d", ready);
                return MQTT_FAILURE;
            }
        }

        int count = ssl_recv(network->ssl, buffer + received, length - received);
        if (count <= 0) {
            int error = ssl_get_error(network->ssl, count);
            A1_LOG("Bemfa TLS read ended: rc=%d ssl_error=%d", count, error);
            return MQTT_FAILURE;
        }
        received += count;
    }
    return received;
}

/* 使用证书和服务器名称发起 TLS 1.2 握手。 */
int a1_bemfa_connect(Network *network, int *tls_error)
{
    char host[] = A1_BEMFA_HOST;
    char *ca = bemfa_connection_ca;
    if (!ca[0]) return MQTT_FAILURE;
    if (NewNetwork(network, host, A1_BEMFA_PORT, (ssl_opts){0}) != MQTT_SUCCESS)
        return MQTT_FAILURE;

    ssl_set_client_version(TLS_V1_2_MODE);
    size_t ca_length = strlen(ca);
    network->ssl = ssl_connect_sni(network->my_socket, ca_length + 1, ca, host, tls_error);
    if (!network->ssl) {
        network->disconnect(network);
        A1_LOG("Bemfa TLS failed: rc=%d utc=%ld CA bytes=%u",
               *tls_error, (long)time(NULL), (unsigned)ca_length);
        return A1_BEMFA_TLS_FAILURE;
    }
    network->ssl_flag |= MICO_MQTT_CLIENT_SSL_ENABLE;
    network->mqttread = bemfa_tls_read;
    return MQTT_SUCCESS;
}

/* 按 # 拆分当前报文，所有字段验证通过后一次性应用。 */
static void bemfa_apply_message(MessageData *message)
{
    const char *text = message->message->payload;
    size_t size = message->message->payloadlen;

    struct {
        const char *text;
        size_t length;
    } fields[3];
    unsigned count = 0;
    size_t start = 0;
    for (size_t i = 0; i <= size; ++i) {
        if (i < size && text[i] != '#') continue;
        if (count == sizeof(fields) / sizeof(fields[0]) || i == start) {
            A1_LOG("Bemfa RX ignored: invalid field count");
            return;
        }
        fields[count].text = text + start;
        fields[count++].length = i - start;
        start = i + 1;
    }

    if (count == 1 && fields[0].length == 3 && memcmp(fields[0].text, "off", 3) == 0) {
        if (!cfg->power) return; /* 保留后来独立开启的灯。 */
        a1_set_power(false);
    } else if (fields[0].length == 2 && memcmp(fields[0].text, "on", 2) == 0) {
        if (count == 1 && a1_fan_output_speed() > 0) return;
        int mode = A1_FAN_MODE_LOW;
        bool lamp = false;
        if (count >= 2) {
            int gear = fields[1].text[0] - '0';
            if (fields[1].length != 1 || gear < BEMFA_FIRST_GEAR || gear > BEMFA_LAST_GEAR) {
                A1_LOG("Bemfa RX ignored: invalid gear");
                return;
            }
            mode = A1_FAN_MODE_SLEEP + gear - BEMFA_FIRST_GEAR;
        }
        if (count == 3) {
            char flag = fields[2].text[0];
            if (fields[2].length != 1 || (flag != '0' && flag != '1')) {
                A1_LOG("Bemfa RX ignored: invalid lamp field");
                return;
            }
            lamp = flag == '1';
        }
        cfg->mode = mode;
        a1_set_power(true);
        if (count == 3) cfg->led = lamp;
    } else {
        A1_LOG("Bemfa RX ignored: unrecognized command");
        return;
    }
    a1_apply();
    cfg_dirty = 1;
}

/* 手动转速取最近的巴法档位，停机上报 off。 */
static void bemfa_state(char *output, size_t capacity)
{
    if (!cfg->power || cfg->lock) {
        snprintf(output, capacity, "off");
        return;
    }

    int speed = a1_fan_target_speed();
    unsigned nearest = BEMFA_FIRST_GEAR;
    int lower = a1_fan_preset_speed(A1_FAN_MODE_SLEEP);
    for (unsigned gear = BEMFA_FIRST_GEAR + 1; gear <= BEMFA_LAST_GEAR; gear++) {
        int upper = a1_fan_preset_speed(A1_FAN_MODE_SLEEP + (int)gear - BEMFA_FIRST_GEAR);
        if (2 * speed < lower + upper) break;
        nearest = gear;
        lower = upper;
    }
    snprintf(output, capacity, "on#%u#%d", nearest, cfg->led != 0);
}


/* 串行应用巴法下行指令，避免与 HA 命令交错写入设备状态。 */
static void bemfa_on_message(MessageData *message)
{
    a1_mqtt_command_lock();
    bemfa_apply_message(message);
    a1_mqtt_command_unlock();
}

/* 巴法以设备私钥作为 MQTT Client ID。 */
void a1_bemfa_login(MQTTPacket_connectData *data, char *key)
{
    data->clientID.cstring = key;
}

/* 订阅巴法下行主题，重连后强制补报一次状态。 */
int a1_bemfa_subscribe(Client *client)
{
    bemfa_last_state[0] = 0;
    return MQTTSubscribe(client, A1_BEMFA_TOPIC, QOS0, bemfa_on_message);
}

/* 仅在巴法状态发生变化时向上行主题发布。 */
int a1_bemfa_publish_state(Client *client)
{
    char state[A1_BEMFA_STATE_SIZE];
    a1_mqtt_command_lock();
    bemfa_state(state, sizeof(state));
    a1_mqtt_command_unlock();
    if (!strcmp(bemfa_last_state, state)) return MQTT_SUCCESS;

    int rc = a1_mqtt_publish(client, A1_BEMFA_TOPIC_UP, state, false);
    if (rc == MQTT_SUCCESS) strcpy(bemfa_last_state, state);
    return rc;
}
