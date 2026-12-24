#include "serial_settings.h"

#include <errno.h>
#include <stdbool.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/time.h>
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#ifndef RASPIAUDIO_SERIAL_INLINE
#include "freertos/idf_additions.h"
#endif
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "cJSON.h"

enum { ACK, DATA, DONE, FAILED, HELLO };
enum { RESPONSE = 0x84, MAX_PATH = 160, MAX_BODY = 10239, MAX_RESPONSE = 768 * 1024 };

typedef struct {
    uint16_t id, port;
    uint8_t method, content;
    char path[MAX_PATH + 1];
    uint8_t *body;
    size_t expected, used;
    serial_settings_tx tx;
} request_t;

static request_t pending;
static atomic_bool busy;

bool serial_settings_active(void) { return atomic_load(&busy); }

static void emit(serial_settings_tx tx, uint16_t id, uint8_t type, const void *data, size_t size) {
    uint8_t payload[255] = {id & 255, id >> 8, type};
    if (size) memcpy(payload + 3, data, size);
    tx(RESPONSE, payload, size + 3);
}

static void fail(serial_settings_tx tx, uint16_t id, const char *message) {
    emit(tx, id, FAILED, message, strlen(message));
}

static void clear_request(request_t *request) {
    volatile uint8_t *data = request->body;
    for (size_t i = 0; i < request->expected && data; ++i) data[i] = 0;
    free(request->body);
    memset(request, 0, sizeof(*request));
}

static bool is_route(const char *path, const char *expected) {
    const size_t n = strlen(expected);
    return !strncmp(path, expected, n) && (!path[n] || path[n] == '?');
}

static bool allowed(const char *profile, uint8_t method, const char *path) {
    if (strstr(path, "..") || strchr(path, '%')) return false;
    if (!strcmp(profile, "muse-s3")) {
        if (method == 0) return is_route(path, "/") || is_route(path, "/system") || is_route(path, "/api/system") ||
            is_route(path, "/setup") || is_route(path, "/rescan");
        if (method != 1) return false;
        const char *routes[] = {
#if ENABLE_MUSE_LMS
            "/api/speaker", "/api/lms", "/api/homeassistant", "/api/wake", "/api/remote", "/api/display", "/api/startup-image",
#endif
            "/api/airplay", "/api/sendspin", "/api/sendspin/token", "/api/group", "/api/sendspin/forget",
            "/api/sound", "/api/restart", "/wifi/save", "/wifi/forget", "/radio/save", "/radio/pick",
            "/radio/clear", "/radio/defaults", "/restart"};
        for (size_t i = 0; i < sizeof(routes) / sizeof(*routes); ++i) if (is_route(path, routes[i])) return true;
        return false;
    }
    if (!strcmp(profile, "mncast-s31")) {
        if (method == 0 && (is_route(path, "/sendspin.json") || is_route(path, "/audio-diagnostics.json"))) return true;
        if (method == 1 && is_route(path, "/sendspin.json")) return true;
    }
    if (method == 0) {
        if (!strncmp(path, "/css/", 5) || !strncmp(path, "/js/", 4)) return true;
        const char *routes[] = {"/", "/ap.json", "/scan.json", "/config.json", "/status.json", "/commands.json",
            "/messages.json"};
        for (size_t i = 0; i < sizeof(routes) / sizeof(*routes); ++i) if (is_route(path, routes[i])) return true;
        return false;
    }
    if (method == 2) return is_route(path, "/connect.json");
    if (method != 1) return false;
    const char *routes[] = {"/config.json", "/connect.json", "/commands.json", "/reboot.json",
        "/recovery.json", "/reboot_ota.json"};
    for (size_t i = 0; i < sizeof(routes) / sizeof(*routes); ++i) if (is_route(path, routes[i])) return true;
    return false;
}

static bool settings_command(const request_t *request) {
    if (!is_route(request->path, "/commands.json") || request->method != 1) return true;
    cJSON *body = cJSON_ParseWithLength((const char *)request->body, request->used);
    const char *command = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(body, "command"));
    const bool valid = command && !strncmp(command, "cfg-", 4) && !strpbrk(command, "\r\n");
    cJSON_Delete(body);
    return valid;
}

static bool write_all(int socket_fd, const void *data, size_t size) {
    const char *bytes = data;
    while (size) {
        const int sent = send(socket_fd, bytes, size, 0);
        if (sent <= 0) return false;
        bytes += sent;
        size -= (size_t)sent;
    }
    return true;
}

typedef struct {
    char headers[1024];
    size_t header_size, body_size, body_expected;
    bool headers_read, length_known, chunked;
    char ending[7];
} http_response_t;

/* ESP-IDF's HTTP server can keep a socket alive even for a request with
 * Connection: close. Detect the end of its fixed and chunked responses. */
static bool response_complete(http_response_t *response, const uint8_t *bytes, size_t length) {
    size_t offset = 0;
    if (!response->headers_read) {
        while (offset < length && response->header_size + 1 < sizeof(response->headers)) {
            response->headers[response->header_size++] = bytes[offset++];
            if (response->header_size >= 4 && !memcmp(response->headers + response->header_size - 4, "\r\n\r\n", 4)) {
                response->headers[response->header_size] = 0;
                response->headers_read = true;
                const char *content_length = strcasestr(response->headers, "\r\nContent-Length:");
                const char *encoding = strcasestr(response->headers, "\r\nTransfer-Encoding:");
                if (encoding) {
                    encoding += sizeof("\r\nTransfer-Encoding:") - 1;
                    encoding += strspn(encoding, " \t");
                    response->chunked = !strncasecmp(encoding, "chunked", 7);
                }
                response->length_known = content_length && !response->chunked;
                if (response->length_known) response->body_expected = strtoul(content_length + 17, NULL, 10);
                break;
            }
        }
        if (!response->headers_read) return false;
    }
    response->body_size += length - offset;
    if (response->length_known) return response->body_size >= response->body_expected;
    if (!response->chunked) return false;
    while (offset < length) {
        memmove(response->ending, response->ending + 1, sizeof(response->ending) - 1);
        response->ending[sizeof(response->ending) - 1] = bytes[offset++];
    }
    return (response->body_size >= sizeof(response->ending) &&
            !memcmp(response->ending, "\r\n0\r\n\r\n", sizeof(response->ending))) ||
           (response->body_size == 5 && !memcmp(response->ending + 2, "0\r\n\r\n", 5));
}

static void fetch_request(void *arg) {
    request_t *r = arg;
    const char *error = NULL;
    int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) {
        error = "The radio could not open its settings connection.";
    } else {
        struct timeval timeout = {.tv_sec = 5};
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
        struct sockaddr_in address = {.sin_family = AF_INET, .sin_port = htons(r->port),
                                      .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
        const char *verbs[] = {"GET", "POST", "DELETE"};
        const char *types[] = {"application/json", "application/x-www-form-urlencoded"};
        char header[480];
        const int length = snprintf(header, sizeof(header),
            "%s %s HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\nX-Muse-Settings: 1\r\n"
            "X-MnCast-Action: sendspin\r\nContent-Type: %s\r\nContent-Length: %u\r\n\r\n",
            verbs[r->method], r->path, types[r->content], (unsigned)r->used);
        if (connect(fd, (const struct sockaddr *)&address, sizeof(address))) {
            error = "The settings page is still starting. Try again.";
        } else if (length <= 0 || length >= sizeof(header) || !write_all(fd, header, (size_t)length) ||
                   (r->used && !write_all(fd, r->body, r->used))) {
            error = "The settings request could not be sent.";
        } else {
            uint8_t buffer[252];
            size_t total = 0;
            int count;
            http_response_t response = {0};
            while ((count = recv(fd, buffer, sizeof(buffer), 0)) > 0) {
                total += count;
                if (total > MAX_RESPONSE) { error = "Settings response too large."; break; }
                emit(r->tx, r->id, DATA, buffer, (size_t)count);
                if (response_complete(&response, buffer, (size_t)count)) break;
            }
            if (!error && (count < 0 || total == 0)) error = "The settings response timed out.";
        }
        close(fd);
    }
    const serial_settings_tx tx = r->tx;
    const uint16_t id = r->id;
    clear_request(r);
    atomic_store(&busy, false);
    if (error) fail(tx, id, error);
    else emit(tx, id, DONE, NULL, 0);
}

#ifndef RASPIAUDIO_SERIAL_INLINE
static void fetch_task(void *request) {
    fetch_request(request);
    vTaskDeleteWithCaps(NULL);
}
#endif

void serial_settings_handle(const uint8_t *rpc, size_t length, serial_settings_tx tx,
                            const char *profile, uint16_t http_port) {
    if (length < 5 || rpc[0] != SERIAL_SETTINGS_RPC || rpc[1] != length - 2) return;
    const uint8_t *body = rpc + 5;
    const size_t size = length - 5;
    const uint16_t id = rpc[3] | (uint16_t)rpc[4] << 8;
    if (rpc[2] == 'I') {
        emit(tx, id, HELLO, profile, strlen(profile));
        return;
    }
    if (atomic_load(&busy)) { fail(tx, id, "Another settings request is running."); return; }
    switch (rpc[2]) {
        case 'B': {
            clear_request(&pending);
            if (size <= 4 || size - 4 > MAX_PATH || body[0] > 2 || body[1] > 1 || !http_port) {
                fail(tx, id, "Invalid settings request."); return;
            }
            const size_t payload_size = body[2] | (size_t)body[3] << 8;
            bool valid_path = body[4] == '/';
            for (size_t i = 4; i < size; ++i) valid_path &= body[i] > 32 && body[i] < 127;
            if (payload_size > MAX_BODY || (!body[0] && payload_size) || !valid_path) {
                fail(tx, id, "Invalid settings payload."); return;
            }
            memcpy(pending.path, body + 4, size - 4);
            if (!allowed(profile, body[0], pending.path)) {
                fail(tx, id, "This route is unavailable over USB."); return;
            }
            if (payload_size) {
                pending.body = heap_caps_malloc(payload_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
                if (!pending.body) { fail(tx, id, "The radio is low on memory."); return; }
            }
            pending.id = id;
            pending.tx = tx;
            pending.expected = payload_size;
            pending.method = body[0];
            pending.content = body[1];
            pending.port = http_port;
            break;
        }
        case 'W':
            if (id != pending.id || !pending.tx || !size || size > pending.expected - pending.used) {
                fail(tx, id, "Invalid settings fragment."); return;
            }
            memcpy(pending.body + pending.used, body, size);
            pending.used += size;
            break;
        case 'R':
            if (id != pending.id || !pending.tx || pending.used != pending.expected || !settings_command(&pending)) {
                clear_request(&pending);
                fail(tx, id, "Incomplete request or unsupported command."); return;
            }
            atomic_store(&busy, true);
#ifdef RASPIAUDIO_SERIAL_INLINE
            // The legacy Improv worker is outside the UART input task.
            fetch_request(&pending);
#else
            if (xTaskCreateWithCaps(fetch_task, "usb_settings", 6144, &pending, 2, NULL,
                                    MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
                clear_request(&pending);
                atomic_store(&busy, false);
                fail(tx, id, "The settings task could not start.");
            }
#endif
            return;
        default:
            fail(tx, id, "Unknown settings request."); return;
    }
    emit(tx, id, ACK, NULL, 0);
}
