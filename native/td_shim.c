#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef int (*td_create_client_id_fn)(void);
typedef void (*td_send_fn)(int client_id, const char *request);
typedef const char *(*td_receive_fn)(double timeout);
typedef const char *(*td_execute_fn)(const char *request);

static td_create_client_id_fn g_td_create = NULL;
static td_send_fn g_td_send = NULL;
static td_receive_fn g_td_receive = NULL;
static td_execute_fn g_td_execute = NULL;
static int g_td_loaded = 0;

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static INIT_ONCE g_td_once = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK td_load_once(PINIT_ONCE once, PVOID param, PVOID *ctx) {
    (void)once;
    (void)param;
    (void)ctx;
    static const char *const candidates[] = {
        "tdjson.dll",
        "libtdjson.dll",
        NULL,
    };
    for (int i = 0; candidates[i] != NULL; i++) {
        HMODULE h = LoadLibraryA(candidates[i]);
        if (!h) {
            continue;
        }
        td_create_client_id_fn fn_create = (td_create_client_id_fn)(void *)GetProcAddress(h, "td_create_client_id");
        td_send_fn fn_send = (td_send_fn)(void *)GetProcAddress(h, "td_send");
        td_receive_fn fn_receive = (td_receive_fn)(void *)GetProcAddress(h, "td_receive");
        td_execute_fn fn_execute = (td_execute_fn)(void *)GetProcAddress(h, "td_execute");
        if (fn_create && fn_send && fn_receive && fn_execute) {
            g_td_create = fn_create;
            g_td_send = fn_send;
            g_td_receive = fn_receive;
            g_td_execute = fn_execute;
            g_td_loaded = 1;
            break;
        }
    }
    return TRUE;
}

static int ensure_td_loaded(void) {
    InitOnceExecuteOnce(&g_td_once, td_load_once, NULL, NULL);
    return g_td_loaded;
}

#else
#include <dlfcn.h>
#include <pthread.h>

static pthread_once_t g_td_once = PTHREAD_ONCE_INIT;

static void td_load_once(void) {
    static const char *const candidates[] = {
#if defined(__APPLE__)
        "@loader_path/lib/libtdjson.dylib",
        "/opt/homebrew/lib/libtdjson.dylib",
        "/usr/local/lib/libtdjson.dylib",
        "libtdjson.dylib",
#else
        "libtdjson.so",
        "libtdjson.so.1",
        "/usr/local/lib/libtdjson.so",
        "/usr/lib/libtdjson.so",
        "/usr/lib/x86_64-linux-gnu/libtdjson.so",
        "/usr/lib/aarch64-linux-gnu/libtdjson.so",
#endif
        NULL,
    };
    for (int i = 0; candidates[i] != NULL; i++) {
        void *h = dlopen(candidates[i], RTLD_LAZY | RTLD_LOCAL);
        if (!h) {
            continue;
        }
        td_create_client_id_fn fn_create = (td_create_client_id_fn)dlsym(h, "td_create_client_id");
        td_send_fn fn_send = (td_send_fn)dlsym(h, "td_send");
        td_receive_fn fn_receive = (td_receive_fn)dlsym(h, "td_receive");
        td_execute_fn fn_execute = (td_execute_fn)dlsym(h, "td_execute");
        if (fn_create && fn_send && fn_receive && fn_execute) {
            g_td_create = fn_create;
            g_td_send = fn_send;
            g_td_receive = fn_receive;
            g_td_execute = fn_execute;
            g_td_loaded = 1;
            break;
        }
    }
}

static int ensure_td_loaded(void) {
    pthread_once(&g_td_once, td_load_once);
    return g_td_loaded;
}
#endif

int32_t nimbus_td_create(void) {
    if (!ensure_td_loaded()) {
        return -1;
    }
    return (int32_t)g_td_create();
}

int32_t nimbus_td_send(int32_t client_id, const uint8_t *json, size_t len) {
    if (!ensure_td_loaded()) {
        return -1;
    }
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
    g_td_send((int)client_id, buf);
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
    if (!ensure_td_loaded()) {
        return 0;
    }
    const char *res = g_td_receive(timeout_s);
    return copy_td_result(res, out, cap);
}

int64_t nimbus_td_execute(const uint8_t *json, size_t len, uint8_t *out, size_t cap) {
    if (!ensure_td_loaded()) {
        return 0;
    }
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
    const char *res = g_td_execute(buf);
    free(buf);
    return copy_td_result(res, out, cap);
}
