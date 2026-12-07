#include "core/a1_config.h"
#include "core/a1_schedule.h"
#include "network/a1_mqtt.h"
#include "network/a1_bemfa.h"
#include "network/a1_ha.h"
#include "network/a1_wifi.h"
#include "http_parse.h"
#include <ctype.h>

#define BEMFA_CONFIG_TAG 0x42454d31U

#define A1_MQTT_POST_BODY_SIZE 4096U
#define A1_MQTT_HA_STACK_BYTES (4U * 1024U)
#define A1_MQTT_BEMFA_STACK_BYTES (8U * 1024U)
#define A1_MQTT_LOCAL_ON 0xa1U
#define A1_MQTT_LOCAL_OFF 0xa2U

/* 使用原配置结构尾部的填充字节，保留 Flash 配置长度。 */
_Static_assert(offsetof(a1_config_t, mqtt_local_mode) == sizeof(a1_config_t) - 1,
               "MQTT local mode must occupy existing config padding");
#define A1_MQTT_RETRY_MS 3000U
#define A1_MQTT_RECONNECT_MS 5000U
#define A1_MQTT_COMMAND_TIMEOUT_MS 5000U
#define A1_MQTT_YIELD_MS 1000U
#define A1_MQTT_KEEPALIVE_SECONDS 60U
#define A1_MQTT_PROTOCOL_3_1_1 4U

static char mqtt_post_body[A1_MQTT_POST_BODY_SIZE];

typedef struct {
    Client client;
    Network network;
    uint32_t revision;
    uint32_t status_revision;
    const char *stage;
    int error;
    bool connected;
    bool started;
} mqtt_session_t;

static mqtt_session_t ha_session;
static mqtt_session_t bemfa_session;
typedef struct {
    char host[sizeof(cfg->mqtt_host)];
    char user[sizeof(cfg->mqtt_user)];
    char pass[sizeof(cfg->mqtt_pass)];
    uint16_t port;
} mqtt_settings_t;

static mico_mutex_t mqtt_settings_lock;
static mico_mutex_t mqtt_command_lock;

/* 在持有配置锁时复制当前 Broker 设置。 */
static mqtt_settings_t mqtt_settings_get(void)
{
    mqtt_settings_t settings;
    memcpy(settings.host, cfg->mqtt_host, sizeof(settings.host));
    memcpy(settings.user, cfg->mqtt_user, sizeof(settings.user));
    memcpy(settings.pass, cfg->mqtt_pass, sizeof(settings.pass));
    settings.host[sizeof(settings.host) - 1] = '\0';
    settings.user[sizeof(settings.user) - 1] = '\0';
    settings.pass[sizeof(settings.pass) - 1] = '\0';
    settings.port = cfg->mqtt_port;
    return settings;
}

/* 在持有配置锁时将 Broker 设置写入设备配置。 */
static void mqtt_settings_set(const mqtt_settings_t *settings)
{
    memcpy(cfg->mqtt_host, settings->host, sizeof(cfg->mqtt_host));
    memcpy(cfg->mqtt_user, settings->user, sizeof(cfg->mqtt_user));
    memcpy(cfg->mqtt_pass, settings->pass, sizeof(cfg->mqtt_pass));
    cfg->mqtt_port = settings->port;
}

/* 检查当前连接是否仍对应设备保存的配置。 */
static bool mqtt_revision_matches(const mqtt_session_t *link, uint32_t revision)
{
    mico_rtos_lock_mutex(&mqtt_settings_lock);
    bool matches = revision == link->revision;
    mico_rtos_unlock_mutex(&mqtt_settings_lock);
    return matches;
}

/* 按主题发布 MQTT 消息。 */
int a1_mqtt_publish(Client *client, const char *topic, const char *payload, bool retain)
{
    MQTTMessage m; memset(&m,0,sizeof(m));
    m.qos = QOS0; m.retained = retain; m.payload = (void*)payload; m.payloadlen = strlen(payload);
    return MQTTPublish(client, topic, &m);
}
/* 序列化两路控制命令及其状态快照。 */
void a1_mqtt_command_lock(void)
{
    mico_rtos_lock_mutex(&mqtt_command_lock);
}

/* 释放控制锁，网络读写在锁外执行。 */
void a1_mqtt_command_unlock(void)
{
    mico_rtos_unlock_mutex(&mqtt_command_lock);
}

/* 仅更新仍对应当前配置的连接状态。 */
static void mqtt_session_status(mqtt_session_t *link, uint32_t revision,
                                const char *stage, int error, bool connected)
{
    mico_rtos_lock_mutex(&mqtt_settings_lock);
    if (link->revision == revision) {
        link->status_revision = revision;
        link->stage = stage;
        link->error = error;
        link->connected = connected;
    }
    mico_rtos_unlock_mutex(&mqtt_settings_lock);
}

/* 诊断时获取当前剩余堆空间。 */
static unsigned long mqtt_free_heap(void)
{
    const micoMemInfo_t *memory = MicoGetMemoryInfo();
    return memory ? (unsigned long)memory->free_memory : 0;
}

/* 每个服务独立处理握手、订阅、保活和重连。 */
static void a1_mqtt_thread(mico_thread_arg_t arg)
{
    bool bemfa = arg != 0;
    mqtt_session_t *link = bemfa ? &bemfa_session : &ha_session;
    Client *client = &link->client;
    Network *network = &link->network;
    const char *name = bemfa ? "Bemfa" : "HA";

    while (1) {
        union {
            mqtt_settings_t broker;
            char key[A1_BEMFA_KEY_SIZE];
        } settings;

        mico_rtos_lock_mutex(&mqtt_settings_lock);
        uint32_t revision = link->revision;
        bool configured;
        if (bemfa) {
            memcpy(settings.key, cfg->bemfa_key, sizeof(settings.key));
            configured = cfg->bemfa_enabled == 1 && settings.key[0];
            if (configured) a1_bemfa_prepare_ca(cfg->bemfa_ca);
        } else {
            settings.broker = mqtt_settings_get();
            configured = cfg->mqtt_local_mode == A1_MQTT_LOCAL_ON && settings.broker.host[0];
        }
        if (!configured) link->started = false;
        mico_rtos_unlock_mutex(&mqtt_settings_lock);
        if (!configured) {
            mico_rtos_delete_thread(NULL);
            return;
        }

        bool wifi_up = a1_wifi_is_up();
        if (!wifi_up || (bemfa && !a1_schedule_time_ready())) {
            mqtt_session_status(link, revision, wifi_up ? "time" : "wifi", 0, false);
            mico_thread_msleep(A1_MQTT_RETRY_MS);
            continue;
        }

        mqtt_session_status(link, revision, "network", 0, false);
        int tls_error = 0;
        if (bemfa)
            A1_LOG("Bemfa TLS start, heap=%lu", mqtt_free_heap());
        int rc = bemfa ? a1_bemfa_connect(network, &tls_error) :
                         a1_ha_connect(network, settings.broker.host, settings.broker.port);
        if (rc != MQTT_SUCCESS) {
            mqtt_session_status(link, revision, rc == A1_BEMFA_TLS_FAILURE ? "tls" : "tcp",
                                tls_error ? tls_error : rc, false);
            mico_thread_msleep(A1_MQTT_RETRY_MS);
            continue;
        }
        rc = MQTTClientInit(client, network, A1_MQTT_COMMAND_TIMEOUT_MS);
        if (rc != MQTT_SUCCESS) {
            mqtt_session_status(link, revision, "init", rc, false);
            network->disconnect(network);
            mico_thread_msleep(A1_MQTT_RETRY_MS);
            continue;
        }

        MQTTPacket_connectData cd = MQTTPacket_connectData_initializer;
        cd.MQTTVersion = A1_MQTT_PROTOCOL_3_1_1;
        cd.keepAliveInterval = A1_MQTT_KEEPALIVE_SECONDS;
        cd.cleansession = 1;
        if (bemfa) a1_bemfa_login(&cd, settings.key);
        else a1_ha_login(&cd, settings.broker.user, settings.broker.pass);
        rc = MQTTConnect(client, &cd);
        bool connected = rc == MQTT_SUCCESS;
        const char *stage = "login";
        if (connected && mqtt_revision_matches(link, revision)) {
            stage = "subscribe";
            rc = bemfa ? a1_bemfa_subscribe(client) : a1_ha_subscribe(client);
            if (rc == MQTT_SUCCESS) {
                mqtt_session_status(link, revision, "online", 0, true);
                A1_LOG("%s MQTT connected, heap=%lu", name, mqtt_free_heap());
                const char *end_reason = NULL;
                uint32_t online_since = mico_rtos_get_time();
                if (!bemfa) {
                    rc = a1_ha_online(client);
                    if (rc != MQTT_SUCCESS) end_reason = "availability";
                }
                stage = "lost";
                while (rc == MQTT_SUCCESS && mqtt_revision_matches(link, revision) && a1_wifi_is_up()) {
                    if (bemfa) {
                        rc = a1_bemfa_publish_state(client);
                        if (rc != MQTT_SUCCESS) {
                            end_reason = "publish";
                            break;
                        }
                    }
                    rc = MQTTYield(client, A1_MQTT_YIELD_MS);
                    if (rc != MQTT_SUCCESS) {
                        end_reason = "yield";
                        break;
                    }
                    if (!bemfa) a1_ha_publish_state(client, false);
                }
                if (!end_reason) end_reason = a1_wifi_is_up() ? "config" : "wifi";
                A1_LOG("%s MQTT ended: reason=%s rc=%d uptime_ms=%lu heap=%lu",
                       name, end_reason, rc, (unsigned long)(mico_rtos_get_time() - online_since),
                       mqtt_free_heap());
                if (!bemfa && a1_wifi_is_up()) a1_ha_offline(client);
            }
        }
        mqtt_session_status(link, revision, stage, rc, false);
        /* 异常退出由 Broker 发布遗嘱，主动退出则正常断开。 */
        if (connected && rc == MQTT_SUCCESS) MQTTDisconnect(client);
        MQTTClientDeinit(client);
        network->disconnect(network);
        if (mqtt_revision_matches(link, revision))
            mico_thread_msleep(connected ? A1_MQTT_RECONNECT_MS : A1_MQTT_RETRY_MS);
    }
}

/* 返回连接状态，旧字段继续反映当前选中的兼容会话。 */
static int mqtt_status(httpd_request_t *req)
{
    bool wifi_up = a1_wifi_is_up();
    mico_rtos_lock_mutex(&mqtt_settings_lock);
    mqtt_settings_t settings = mqtt_settings_get();
    bool bemfa_enabled = cfg->bemfa_enabled == 1;
    bool ha_enabled = cfg->mqtt_local_mode == A1_MQTT_LOCAL_ON;
    bool has_key = cfg->bemfa_key[0] != 0;
    bool custom_ca = cfg->bemfa_ca[0] != 0;
    bool ha_current = ha_session.status_revision == ha_session.revision && ha_session.stage;
    bool bemfa_current = bemfa_session.status_revision == bemfa_session.revision && bemfa_session.stage;
    bool ha_online = ha_enabled && wifi_up && ha_current && ha_session.connected;
    bool bemfa_online = bemfa_enabled && wifi_up && bemfa_current && bemfa_session.connected;
    const char *ha_stage = !wifi_up ? "wifi" : ha_current ? ha_session.stage : "network";
    const char *bemfa_stage = !wifi_up ? "wifi" : bemfa_current ? bemfa_session.stage : "network";
    int ha_error = ha_current && wifi_up ? ha_session.error : 0;
    int bemfa_error = bemfa_current && wifi_up ? bemfa_session.error : 0;
    mico_rtos_unlock_mutex(&mqtt_settings_lock);

    char host[6 * sizeof(settings.host)], user[6 * sizeof(settings.user)];
    char js[sizeof(host) + sizeof(user) + 416];
    json_escape(host, sizeof(host), settings.host);
    json_escape(user, sizeof(user), settings.user);
    snprintf(js, sizeof(js),
             "{\"ok\":1,\"host\":\"%s\",\"port\":%u,\"user\":\"%s\","
             "\"configured\":%d,\"connected\":%d,\"has_password\":%d,"
             "\"ha_enabled\":%d,\"ha_connected\":%d,\"ha_stage\":\"%s\",\"ha_error\":%d,"
             "\"bemfa\":%d,\"bemfa_connected\":%d,\"has_bemfa_key\":%d,\"has_bemfa_ca\":1,"
             "\"bemfa_custom_ca\":%d,\"bemfa_stage\":\"%s\",\"bemfa_error\":%d}",
             host, (unsigned)settings.port, user, bemfa_enabled ? has_key : settings.host[0] != 0,
             bemfa_enabled ? bemfa_online : ha_online, settings.pass[0] != 0,
             ha_enabled, ha_online, ha_stage, ha_error,
             bemfa_enabled, bemfa_online, has_key, custom_ca, bemfa_stage, bemfa_error);
    return send_json(req, js);
}

/* 从网页表单或旧版 API 查询参数读取指定字段。 */
static int mqtt_read_field(httpd_request_t *req, char *body, const char *key, char *value, size_t size)
{
    return body ? httpd_get_tag_from_post_data(body, key, value, size - 1)
                : httpd_get_tag_from_url(req, key, value, size - 1);
}

/* 保存巴法模式、私钥和证书；局域网 Broker 配置独立保留。 */
static int mqtt_save_bemfa(httpd_request_t *req, char *body, bool enabled)
{
    char key[A1_BEMFA_KEY_SIZE + 1];
    char ca[A1_BEMFA_CA_SIZE + 1];
    bool new_key = mqtt_read_field(req, body, "bemfa_key", key, sizeof(key)) == kNoErr && key[0];
    bool new_ca = mqtt_read_field(req, body, "bemfa_ca", ca, sizeof(ca)) == kNoErr && ca[0];
    if (new_key) {
        if (strlen(key) >= A1_BEMFA_KEY_SIZE)
            return send_json(req, "{\"ok\":0,\"err\":\"key\"}");
        for (const char *c = key; *c; c++) {
            if ((unsigned char)*c <= 32 || (unsigned char)*c >= 127)
                return send_json(req, "{\"ok\":0,\"err\":\"key\"}");
        }
    }
    if (new_ca && (strlen(ca) >= A1_BEMFA_CA_SIZE ||
                   strncmp(ca, "-----BEGIN CERTIFICATE-----", 27) != 0 ||
                   strstr(ca, "-----END CERTIFICATE-----") == NULL))
        return send_json(req, "{\"ok\":0,\"err\":\"ca\"}");

    mico_rtos_lock_mutex(&mqtt_settings_lock);
    if (enabled && !new_key && !cfg->bemfa_key[0]) {
        mico_rtos_unlock_mutex(&mqtt_settings_lock);
        return send_json(req, "{\"ok\":0,\"err\":\"credentials\"}");
    }
    bool changed = cfg->bemfa_enabled != enabled ||
                   (new_key && strcmp(cfg->bemfa_key, key)) || (new_ca && strcmp(cfg->bemfa_ca, ca));
    OSStatus result = kNoErr;
    if (changed) {
        char *old_ca = new_ca ? malloc(sizeof(cfg->bemfa_ca)) : NULL;
        if (new_ca && !old_ca) {
            mico_rtos_unlock_mutex(&mqtt_settings_lock);
            return send_json(req, "{\"ok\":0,\"err\":\"save\"}");
        }
        char old_key[A1_BEMFA_KEY_SIZE];
        memcpy(old_key, cfg->bemfa_key, sizeof(old_key));
        if (old_ca) memcpy(old_ca, cfg->bemfa_ca, sizeof(cfg->bemfa_ca));
        bool was_enabled = cfg->bemfa_enabled == 1;
        cfg->bemfa_enabled = enabled;
        if (new_key) {
            memset(cfg->bemfa_key, 0, sizeof(cfg->bemfa_key));
            strcpy(cfg->bemfa_key, key);
        }
        if (new_ca) strcpy(cfg->bemfa_ca, ca);
        result = mico_system_context_update(a1_sys_context);
        if (result == kNoErr) bemfa_session.revision++;
        else {
            cfg->bemfa_enabled = was_enabled;
            memcpy(cfg->bemfa_key, old_key, sizeof(old_key));
            if (old_ca) memcpy(cfg->bemfa_ca, old_ca, sizeof(cfg->bemfa_ca));
        }
        free(old_ca);
    }
    mico_rtos_unlock_mutex(&mqtt_settings_lock);
    if (result != kNoErr) return send_json(req, "{\"ok\":0,\"err\":\"save\"}");
    a1_mqtt_start();
    return mqtt_status(req);
}

/* 校验并保存 Broker 设置，成功后通知 MQTT 线程重新连接。 */
static int mqtt_save(httpd_request_t *req, char *body)
{
    char mode[3], enable_field[3];
    bool has_enable = body && mqtt_read_field(req, body, "enabled", enable_field, sizeof(enable_field)) == kNoErr;
    if (has_enable && strcmp(enable_field, "0") != 0 && strcmp(enable_field, "1") != 0)
        return send_json(req, "{\"ok\":0,\"err\":\"value\"}");
    bool enabled = !has_enable || enable_field[0] == '1';
    bool select_local = false;
    if (body && mqtt_read_field(req, body, "bemfa", mode, sizeof(mode)) == kNoErr) {
        if (strcmp(mode, "1") == 0) return mqtt_save_bemfa(req, body, enabled);
        if (strcmp(mode, "0") != 0)
            return send_json(req, "{\"ok\":0,\"err\":\"value\"}");
        select_local = true;
    }
    char host[65], user[33], pass[33], port[7], clear[3];
    bool has_host = mqtt_read_field(req, body, "host", host, sizeof(host)) == kNoErr;
    bool has_user = mqtt_read_field(req, body, "user", user, sizeof(user)) == kNoErr;
    bool has_pass = mqtt_read_field(req, body, "pass", pass, sizeof(pass)) == kNoErr;
    bool has_port = mqtt_read_field(req, body, "port", port, sizeof(port)) == kNoErr;
    bool clear_pass = body && mqtt_read_field(req, body, "clear", clear, sizeof(clear)) == kNoErr
                      && strcmp(clear, "1") == 0;

    if (!select_local && !has_host && !has_user && !has_pass && !has_port && !clear_pass) {
        return body ? send_json(req, "{\"ok\":0,\"err\":\"request\"}") : mqtt_status(req);
    }

    unsigned long port_number = 0;
    if (has_port) {
        for (const char *digit = port; *digit; digit++) {
            if (!isdigit((unsigned char)*digit))
                return send_json(req, "{\"ok\":0,\"err\":\"port\"}");
        }
        port_number = strtoul(port, NULL, 10);
        if (port_number < 1 || port_number > 65535)
            return send_json(req, "{\"ok\":0,\"err\":\"port\"}");
    }
    if (has_host) {
        for (const char *ch = host; *ch; ch++) {
            if (!isalnum((unsigned char)*ch) && *ch != '.' && *ch != '-')
                return send_json(req, "{\"ok\":0,\"err\":\"host\"}");
        }
    }
    if ((has_host && strlen(host) >= sizeof(cfg->mqtt_host)) ||
        (has_user && strlen(user) >= sizeof(cfg->mqtt_user)) ||
        (has_pass && strlen(pass) >= sizeof(cfg->mqtt_pass)))
        return send_json(req, "{\"ok\":0,\"err\":\"length\"}");

    mico_rtos_lock_mutex(&mqtt_settings_lock);
    mqtt_settings_t old = mqtt_settings_get();
    mqtt_settings_t next = old;
    if (has_host) strcpy(next.host, host);
    if (has_user) strcpy(next.user, user);
    if (has_pass || clear_pass) {
        memset(next.pass, 0, sizeof(next.pass));
        if (!clear_pass) strcpy(next.pass, pass);
    }
    if (has_port) next.port = (uint16_t)port_number;
    uint8_t old_mode = cfg->mqtt_local_mode;
    uint8_t next_mode = select_local ? (enabled ? A1_MQTT_LOCAL_ON : A1_MQTT_LOCAL_OFF) : old_mode;
    if (select_local && enabled && !next.host[0]) {
        mico_rtos_unlock_mutex(&mqtt_settings_lock);
        return send_json(req, "{\"ok\":0,\"err\":\"host\"}");
    }
    bool changed = next_mode != old_mode || strcmp(next.host, old.host) || strcmp(next.user, old.user)
                   || strcmp(next.pass, old.pass) || next.port != old.port;
    OSStatus result = kNoErr;
    if (changed) {
        mqtt_settings_set(&next);
        cfg->mqtt_local_mode = next_mode;
        result = mico_system_context_update(a1_sys_context);
        if (result == kNoErr) ha_session.revision++;
        else {
            mqtt_settings_set(&old);
            cfg->mqtt_local_mode = old_mode;
        }
    }
    mico_rtos_unlock_mutex(&mqtt_settings_lock);
    if (result != kNoErr) return send_json(req, "{\"ok\":0,\"err\":\"save\"}");
    a1_mqtt_start();
    return body ? mqtt_status(req) : h_status(req);
}

/* 读取 MQTT 状态或接收网页提交的有界表单数据。 */
int h_mqtt(httpd_request_t *req)
{
    if (req->type != HTTPD_REQ_TYPE_POST) return mqtt_save(req, NULL);

    char headers[HTTPD_MAX_MESSAGE];
    if (httpd_parse_hdr_tags(req, req->sock, headers, sizeof(headers)) != kNoErr)
        return send_json(req, "{\"ok\":0,\"err\":\"request\"}");
    char *body = mqtt_post_body;
    int length = req->remaining_bytes;
    if (length <= 0 || length >= (int)sizeof(mqtt_post_body))
        return send_json(req, "{\"ok\":0,\"err\":\"length\"}");
    for (int read = 0; read < length;) {
        int count = httpd_recv(req->sock, body + read, length - read, 0);
        if (count <= 0) return send_json(req, "{\"ok\":0,\"err\":\"request\"}");
        read += count;
    }
    body[length] = '\0';
    for (int i = 0; i < length; i++) {
        if (!body[i] || (body[i] == '%' && (i + 2 >= length ||
            !isxdigit((unsigned char)body[i + 1]) || !isxdigit((unsigned char)body[i + 2]) ||
            (body[i + 1] == '0' && body[i + 2] == '0'))))
            return send_json(req, "{\"ok\":0,\"err\":\"request\"}");
    }
    return mqtt_save(req, body);
}

/* 根据设备标识初始化 MQTT 主题。 */
void a1_mqtt_init(void)
{
    mico_rtos_init_mutex(&mqtt_settings_lock);
    mico_rtos_init_mutex(&mqtt_command_lock);
    if (cfg->bemfa_tag != BEMFA_CONFIG_TAG ||
        cfg->bemfa_enabled > 1 || !memchr(cfg->bemfa_key, 0, sizeof(cfg->bemfa_key)) ||
        !memchr(cfg->bemfa_ca, 0, sizeof(cfg->bemfa_ca))) {
        cfg->bemfa_tag = BEMFA_CONFIG_TAG;
        cfg->bemfa_enabled = 0;
        memset(cfg->bemfa_key, 0, sizeof(cfg->bemfa_key));
        memset(cfg->bemfa_ca, 0, sizeof(cfg->bemfa_ca));
    }
    if (cfg->mqtt_local_mode != A1_MQTT_LOCAL_ON && cfg->mqtt_local_mode != A1_MQTT_LOCAL_OFF)
        cfg->mqtt_local_mode = cfg->bemfa_enabled ? A1_MQTT_LOCAL_OFF : A1_MQTT_LOCAL_ON;
    a1_ha_init();

}

/* 持有设置锁时按需创建线程，已创建的线程可在重新启用时复用。 */
static void mqtt_start_service(mqtt_session_t *link, bool bemfa)
{
    if (link->started) return;
    unsigned stack = bemfa ? A1_MQTT_BEMFA_STACK_BYTES : A1_MQTT_HA_STACK_BYTES;
    const char *name = bemfa ? "mqtt-bemfa" : "mqtt-ha";
    OSStatus rc = mico_rtos_create_thread(NULL, MICO_APPLICATION_PRIORITY, name,
                                          a1_mqtt_thread, stack, bemfa);
    link->started = rc == kNoErr;
    if (!link->started) {
        link->status_revision = link->revision;
        link->stage = "thread";
        link->error = rc;
    }
    A1_LOG("%s thread start: stack=%u, rc=%d, heap=%lu", name, stack, (int)rc,
           mqtt_free_heap());
}

/* 仅为已启用且提供凭据的服务分配线程栈。 */
void a1_mqtt_start(void)
{
    mico_rtos_lock_mutex(&mqtt_settings_lock);
    if (cfg->mqtt_local_mode == A1_MQTT_LOCAL_ON && cfg->mqtt_host[0])
        mqtt_start_service(&ha_session, false);
    if (cfg->bemfa_enabled == 1 && cfg->bemfa_key[0])
        mqtt_start_service(&bemfa_session, true);
    mico_rtos_unlock_mutex(&mqtt_settings_lock);
}
