#include "core/a1_config.h"
#include "web/a1_ota.h"
#include "ota_server.h"
#include "http_parse.h"
#include "CheckSumUtils.h"

#define A1_OTA_CHUNK_SIZE 1024
#define A1_OTA_REBOOT_DELAY_MS 800

/* 输出 OTA 状态及进度。 */
static void ota_status_cb(OTA_STATE_E state, float progress)
{
    A1_LOG("OTA state=%d %.1f%%", (int)state, progress);
}

/* 根据请求中的 URL 启动 OTA 下载。 */
int h_ota(httpd_request_t *req)
{
    char url[200] = {0};
    get_str_tag(req, "url", url, sizeof(url));
    if (url[0] == 0) return send_json(req, "{\"ok\":0,\"err\":\"no url\"}");
    send_json(req, "{\"ok\":1}");
    mico_thread_msleep(200);
    A1_LOG("OTA start: %s", url);
    ota_server_start(url, NULL, ota_status_cb);
    return kNoErr;
}

/* 网页上传本地 .ota.bin: POST /api/ota_upload  (请求体 = 原始固件字节流)
 * 解析 Content-Length -> 擦除 OTA 分区 -> 流式写入 -> 写升级表 -> 自动重启 */
int h_ota_upload(httpd_request_t *req)
{
    if (req->type != HTTPD_REQ_TYPE_POST)
        return send_json(req, "{\"ok\":0,\"err\":\"post only\"}");

    /* 先解析 HTTP 头, 拿到 Content-Length (body_nbytes/remaining_bytes) */
    char hdr[HTTPD_MAX_MESSAGE];
    OSStatus rc = httpd_parse_hdr_tags(req, req->sock, hdr, sizeof(hdr));
    if (rc != kNoErr) {
        A1_LOG("OTA up: header parse err %d", rc);
        return send_json(req, "{\"ok\":0,\"err\":\"hdr\"}");
    }

    mico_logic_partition_t *part = MicoFlashGetInfo(MICO_PARTITION_OTA_TEMP);
    int total = req->remaining_bytes;
    A1_LOG("OTA up: %d bytes, partition=%d", total, (int)part->partition_length);
    if (total <= 0 || total > (int)part->partition_length)
        return send_json(req, "{\"ok\":0,\"err\":\"size\"}");

    rc = MicoFlashErase(MICO_PARTITION_OTA_TEMP, 0, part->partition_length);
    if (rc != kNoErr) {
        A1_LOG("OTA up: erase err %d", rc);
        return send_json(req, "{\"ok\":0,\"err\":\"erase\"}");
    }

    uint32_t offset = 0;
    int left = total;
    CRC16_Context checksum;
    CRC16_Init(&checksum);
    static uint8_t buf[A1_OTA_CHUNK_SIZE];  /* 固件分块写入，避免在堆上申请上传缓冲。 */
    while (left > 0) {
        int want = left > A1_OTA_CHUNK_SIZE ? A1_OTA_CHUNK_SIZE : left;
        int r = httpd_recv(req->sock, buf, want, 0);
        if (r <= 0) {
            A1_LOG("OTA up: recv %d (left=%d)", r, left);
            A1_LOG("OTA up: INCOMPLETE left=%d", left);
            return send_json(req, "{\"ok\":0,\"err\":\"incomplete\"}");
        }
        rc = MicoFlashWrite(MICO_PARTITION_OTA_TEMP, &offset, buf, r);
        if (rc != kNoErr) {
            A1_LOG("OTA up: write err %d offset=%lu", rc, (unsigned long)offset);
            return send_json(req, "{\"ok\":0,\"err\":\"write\"}");
        }
        CRC16_Update(&checksum, buf, r);
        left -= r;
    }

    uint16_t crc = 0;
    CRC16_Final(&checksum, &crc);
    rc = mico_ota_switch_to_new_fw((int)offset, crc);
    if (rc != kNoErr) {
        A1_LOG("OTA up: switch err %d", rc);
        return send_json(req, "{\"ok\":0,\"err\":\"switch\"}");
    }
    A1_LOG("OTA up: OK %lu bytes crc=%04x, rebooting", (unsigned long)offset, crc);
    char response[64];
    snprintf(response, sizeof(response), "{\"ok\":1,\"bytes\":%lu,\"reboot\":1}", (unsigned long)offset);
    send_json(req, response);
    mico_thread_msleep(A1_OTA_REBOOT_DELAY_MS);
    mico_system_power_perform(a1_sys_context, eState_Software_Reset);
    return kNoErr;
}
