#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

extern int td_create_client_id(void);
extern void td_send(int client_id, const char *request);
extern const char *td_receive(double timeout);
extern const char *td_execute(const char *request);

int32_t nimbus_td_create(void) {
    return (int32_t)td_create_client_id();
}

int32_t nimbus_td_send(int32_t client_id, const uint8_t *json, size_t len) {
    if (!json && len > 0) {
        return -1;
    }
    char *buf = (char *)malloc(len + 1);
    if (!buf) {
        return -1;
    }
    if (len > 0) {
        memcpy(buf, json, len);
    }
    buf[len] = '\0';
    td_send((int)client_id, buf);
    free(buf);
    return 0;
}

static int64_t copy_td_result(const char *res, uint8_t *out, size_t cap) {
    if (!res) {
        return 0;
    }
    size_t len = strlen(res);
    if (len > cap) {
        return -(int64_t)len;
    }
    if (len > 0 && out) {
        memcpy(out, res, len);
    }
    return (int64_t)len;
}

int64_t nimbus_td_receive(double timeout_s, uint8_t *out, size_t cap) {
    const char *res = td_receive(timeout_s);
    return copy_td_result(res, out, cap);
}

int64_t nimbus_td_execute(const uint8_t *json, size_t len, uint8_t *out, size_t cap) {
    if (!json && len > 0) {
        return -1;
    }
    char *buf = (char *)malloc(len + 1);
    if (!buf) {
        return -1;
    }
    if (len > 0) {
        memcpy(buf, json, len);
    }
    buf[len] = '\0';
    const char *res = td_execute(buf);
    free(buf);
    return copy_td_result(res, out, cap);
}
