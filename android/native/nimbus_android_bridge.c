#include <android/asset_manager.h>
#include <android/log.h>
#include <android/native_activity.h>
#include <dirent.h>
#include <jni.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define NIMBUS_LOG_TAG "NimbusAndroid"
#define NIMBUS_QUEUE_CAP 64

extern void nimbus_inner_ANativeActivity_onCreate(
    ANativeActivity *activity,
    void *saved_state,
    size_t saved_state_size);

extern void nimbus_android_bg_exec(const uint8_t *cmd, size_t len);

static JavaVM *g_vm = NULL;
static ANativeActivity *g_activity = NULL;
static AAssetManager *g_asset_mgr = NULL;
static pthread_mutex_t g_path_mu = PTHREAD_MUTEX_INITIALIZER;
static char g_internal_dir[512] = "/data/data/dev.nimbus.cloud/files";
static char g_external_dir[512] = "";

static atomic_int g_oauth_cancel = 0;

typedef struct {
    uint8_t *data;
    size_t len;
} NimbusMsg;

static pthread_mutex_t g_cmd_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_cmd_cv = PTHREAD_COND_INITIALIZER;
static NimbusMsg g_cmd_q[NIMBUS_QUEUE_CAP];
static size_t g_cmd_head = 0;
static size_t g_cmd_tail = 0;
static size_t g_cmd_count = 0;

static pthread_mutex_t g_evt_mu = PTHREAD_MUTEX_INITIALIZER;
static NimbusMsg g_evt_q[NIMBUS_QUEUE_CAP];
static size_t g_evt_head = 0;
static size_t g_evt_tail = 0;
static size_t g_evt_count = 0;

static pthread_once_t g_bg_once = PTHREAD_ONCE_INIT;
static int g_bg_started = 0;

static void copy_cstr_buf(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) {
        return;
    }
    if (!src || src[0] == '\0') {
        dst[0] = '\0';
        return;
    }
    size_t n = strlen(src);
    if (n >= cap) {
        n = cap - 1;
    }
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static int64_t copy_bytes_out(const uint8_t *src, size_t len, uint8_t *out, size_t cap) {
    if (len == 0) {
        return 0;
    }
    if (!out || len > cap) {
        return -(int64_t)len;
    }
    memcpy(out, src, len);
    return (int64_t)len;
}

__attribute__((visibility("default")))
void ANativeActivity_onCreate(
    ANativeActivity *activity,
    void *saved_state,
    size_t saved_state_size) {
    if (activity != NULL) {
        g_activity = activity;
        g_vm = activity->vm;
        g_asset_mgr = activity->assetManager;
        pthread_mutex_lock(&g_path_mu);
        if (activity->internalDataPath != NULL && activity->internalDataPath[0] != '\0') {
            copy_cstr_buf(g_internal_dir, sizeof(g_internal_dir), activity->internalDataPath);
        }
        if (activity->externalDataPath != NULL && activity->externalDataPath[0] != '\0') {
            copy_cstr_buf(g_external_dir, sizeof(g_external_dir), activity->externalDataPath);
        }
        pthread_mutex_unlock(&g_path_mu);
    }
    nimbus_inner_ANativeActivity_onCreate(activity, saved_state, saved_state_size);
}

int64_t nimbus_android_data_dir(uint8_t *out, size_t cap) {
    char buf[512];
    pthread_mutex_lock(&g_path_mu);
    copy_cstr_buf(buf, sizeof(buf), g_internal_dir);
    pthread_mutex_unlock(&g_path_mu);
    size_t len = strlen(buf);
    return copy_bytes_out((const uint8_t *)buf, len, out, cap);
}

int64_t nimbus_android_read_asset(const uint8_t *name, size_t name_len, uint8_t *out, size_t cap) {
    if (!g_asset_mgr || !name || name_len == 0 || name_len >= 256) {
        return 0;
    }
    char path[256];
    memcpy(path, name, name_len);
    path[name_len] = '\0';
    AAsset *asset = AAssetManager_open(g_asset_mgr, path, AASSET_MODE_BUFFER);
    if (!asset) {
        return 0;
    }
    off_t sz = AAsset_getLength(asset);
    if (sz <= 0) {
        AAsset_close(asset);
        return 0;
    }
    size_t len = (size_t)sz;
    if (!out || len > cap) {
        AAsset_close(asset);
        return -(int64_t)len;
    }
    int r = AAsset_read(asset, out, len);
    AAsset_close(asset);
    if (r < 0) {
        return 0;
    }
    return (int64_t)r;
}

int32_t nimbus_android_open_url(const uint8_t *url, size_t len) {
    if (!g_vm || !g_activity || !url || len == 0 || len >= 4096) {
        return -1;
    }
    char url_c[4096];
    memcpy(url_c, url, len);
    url_c[len] = '\0';

    JNIEnv *env = NULL;
    int did_attach = 0;
    jint res = (*g_vm)->GetEnv(g_vm, (void **)&env, JNI_VERSION_1_6);
    if (res == JNI_EDETACHED) {
        if ((*g_vm)->AttachCurrentThread(g_vm, &env, NULL) != 0 || !env) {
            return -1;
        }
        did_attach = 1;
    } else if (res != JNI_OK || !env) {
        return -1;
    }

    int rc = -1;
    jstring jurl = (*env)->NewStringUTF(env, url_c);
    jclass uri_cls = (*env)->FindClass(env, "android/net/Uri");
    jclass intent_cls = (*env)->FindClass(env, "android/content/Intent");
    jclass act_cls = (*env)->GetObjectClass(env, g_activity->clazz);

    if (jurl && uri_cls && intent_cls && act_cls) {
        jmethodID parse_m = (*env)->GetStaticMethodID(env, uri_cls, "parse", "(Ljava/lang/String;)Landroid/net/Uri;");
        jfieldID action_f = (*env)->GetStaticFieldID(env, intent_cls, "ACTION_VIEW", "Ljava/lang/String;");
        jmethodID intent_ctor = (*env)->GetMethodID(env, intent_cls, "<init>", "(Ljava/lang/String;Landroid/net/Uri;)V");
        jmethodID add_flags = (*env)->GetMethodID(env, intent_cls, "addFlags", "(I)Landroid/content/Intent;");
        jmethodID start_act = (*env)->GetMethodID(env, act_cls, "startActivity", "(Landroid/content/Intent;)V");
        if (parse_m && action_f && intent_ctor && add_flags && start_act) {
            jobject uri = (*env)->CallStaticObjectMethod(env, uri_cls, parse_m, jurl);
            jobject action = (*env)->GetStaticObjectField(env, intent_cls, action_f);
            if (uri && action) {
                jobject intent = (*env)->NewObject(env, intent_cls, intent_ctor, action, uri);
                if (intent) {
                    const jint FLAG_ACTIVITY_NEW_TASK = 0x10000000;
                    (*env)->CallObjectMethod(env, intent, add_flags, FLAG_ACTIVITY_NEW_TASK);
                    (*env)->CallVoidMethod(env, g_activity->clazz, start_act, intent);
                    if (!(*env)->ExceptionCheck(env)) {
                        rc = 0;
                    } else {
                        (*env)->ExceptionClear(env);
                    }
                    (*env)->DeleteLocalRef(env, intent);
                }
            }
            if (uri) (*env)->DeleteLocalRef(env, uri);
            if (action) (*env)->DeleteLocalRef(env, action);
        }
    }
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
    }
    if (jurl) (*env)->DeleteLocalRef(env, jurl);
    if (uri_cls) (*env)->DeleteLocalRef(env, uri_cls);
    if (intent_cls) (*env)->DeleteLocalRef(env, intent_cls);
    if (act_cls) (*env)->DeleteLocalRef(env, act_cls);

    if (did_attach) {
        (*g_vm)->DetachCurrentThread(g_vm);
    }
    return rc;
}

static void scan_dir_files(const char *dir_path, char *buf, size_t cap, size_t *pos, int *count, int max_files) {
    if (!dir_path || dir_path[0] == '\0' || *count >= max_files) {
        return;
    }
    DIR *d = opendir(dir_path);
    if (!d) {
        return;
    }
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && *count < max_files) {
        if (ent->d_name[0] == '.') {
            continue;
        }
        char full[768];
        int n = snprintf(full, sizeof(full), "%s/%s", dir_path, ent->d_name);
        if (n <= 0 || (size_t)n >= sizeof(full)) {
            continue;
        }
        struct stat st;
        if (stat(full, &st) != 0 || !S_ISREG(st.st_mode)) {
            continue;
        }
        size_t need = (size_t)n + 1;
        if (*pos + need >= cap) {
            break;
        }
        memcpy(buf + *pos, full, (size_t)n);
        *pos += (size_t)n;
        buf[(*pos)++] = '\n';
        (*count)++;
    }
    closedir(d);
}

int64_t nimbus_android_list_device_files(uint8_t *out, size_t cap) {
    char ext_dir[512];
    pthread_mutex_lock(&g_path_mu);
    copy_cstr_buf(ext_dir, sizeof(ext_dir), g_external_dir);
    pthread_mutex_unlock(&g_path_mu);

    const size_t tmp_cap = 16384;
    char *tmp = (char *)malloc(tmp_cap);
    if (!tmp) {
        return 0;
    }
    size_t pos = 0;
    int count = 0;
    if (ext_dir[0] != '\0') {
        scan_dir_files(ext_dir, tmp, tmp_cap, &pos, &count, 80);
    }
    scan_dir_files("/storage/emulated/0/Download", tmp, tmp_cap, &pos, &count, 80);
    scan_dir_files("/storage/emulated/0/Documents", tmp, tmp_cap, &pos, &count, 80);
    scan_dir_files("/storage/emulated/0/DCIM/Camera", tmp, tmp_cap, &pos, &count, 80);

    int64_t rc = copy_bytes_out((const uint8_t *)tmp, pos, out, cap);
    free(tmp);
    return rc;
}

static void *bg_thread_main(void *arg) {
    (void)arg;
    for (;;) {
        pthread_mutex_lock(&g_cmd_mu);
        while (g_cmd_count == 0) {
            pthread_cond_wait(&g_cmd_cv, &g_cmd_mu);
        }
        NimbusMsg msg = g_cmd_q[g_cmd_head];
        g_cmd_q[g_cmd_head].data = NULL;
        g_cmd_q[g_cmd_head].len = 0;
        g_cmd_head = (g_cmd_head + 1) % NIMBUS_QUEUE_CAP;
        g_cmd_count--;
        pthread_mutex_unlock(&g_cmd_mu);

        if (msg.data != NULL) {
            nimbus_android_bg_exec(msg.data, msg.len);
            free(msg.data);
        }
    }
    return NULL;
}

static void bg_init_once(void) {
    pthread_t th;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 8 * 1024 * 1024);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&th, &attr, bg_thread_main, NULL) == 0) {
        g_bg_started = 1;
    } else {
        __android_log_print(ANDROID_LOG_ERROR, NIMBUS_LOG_TAG, "Failed to spawn bg worker thread");
    }
    pthread_attr_destroy(&attr);
}

int32_t nimbus_android_bg_start(void) {
    pthread_once(&g_bg_once, bg_init_once);
    return g_bg_started ? 0 : -1;
}

int32_t nimbus_android_bg_push_cmd(const uint8_t *cmd, size_t len) {
    if (!cmd || len == 0) {
        return -1;
    }
    uint8_t *copy = (uint8_t *)malloc(len);
    if (!copy) {
        return -1;
    }
    memcpy(copy, cmd, len);

    pthread_mutex_lock(&g_cmd_mu);
    if (g_cmd_count >= NIMBUS_QUEUE_CAP) {
        pthread_mutex_unlock(&g_cmd_mu);
        free(copy);
        return -1;
    }
    g_cmd_q[g_cmd_tail].data = copy;
    g_cmd_q[g_cmd_tail].len = len;
    g_cmd_tail = (g_cmd_tail + 1) % NIMBUS_QUEUE_CAP;
    g_cmd_count++;
    pthread_cond_signal(&g_cmd_cv);
    pthread_mutex_unlock(&g_cmd_mu);
    return 0;
}

int32_t nimbus_android_bg_push_evt(const uint8_t *evt, size_t len) {
    if (!evt || len == 0) {
        return -1;
    }
    uint8_t *copy = (uint8_t *)malloc(len);
    if (!copy) {
        return -1;
    }
    memcpy(copy, evt, len);

    pthread_mutex_lock(&g_evt_mu);
    if (g_evt_count >= NIMBUS_QUEUE_CAP) {
        // Drop oldest event when full so live transfer updates keep progressing.
        free(g_evt_q[g_evt_head].data);
        g_evt_q[g_evt_head].data = NULL;
        g_evt_q[g_evt_head].len = 0;
        g_evt_head = (g_evt_head + 1) % NIMBUS_QUEUE_CAP;
        g_evt_count--;
    }
    g_evt_q[g_evt_tail].data = copy;
    g_evt_q[g_evt_tail].len = len;
    g_evt_tail = (g_evt_tail + 1) % NIMBUS_QUEUE_CAP;
    g_evt_count++;
    pthread_mutex_unlock(&g_evt_mu);
    return 0;
}

int64_t nimbus_android_bg_pop_evt(uint8_t *out, size_t cap) {
    pthread_mutex_lock(&g_evt_mu);
    if (g_evt_count == 0) {
        pthread_mutex_unlock(&g_evt_mu);
        return 0;
    }
    NimbusMsg head = g_evt_q[g_evt_head];
    if (!out || head.len > cap) {
        size_t need = head.len;
        pthread_mutex_unlock(&g_evt_mu);
        return -(int64_t)need;
    }
    memcpy(out, head.data, head.len);
    size_t got = head.len;
    free(head.data);
    g_evt_q[g_evt_head].data = NULL;
    g_evt_q[g_evt_head].len = 0;
    g_evt_head = (g_evt_head + 1) % NIMBUS_QUEUE_CAP;
    g_evt_count--;
    pthread_mutex_unlock(&g_evt_mu);
    return (int64_t)got;
}

void nimbus_android_oauth_set_cancel(int32_t v) {
    atomic_store(&g_oauth_cancel, v ? 1 : 0);
}

int32_t nimbus_android_oauth_is_cancelled(void) {
    return atomic_load(&g_oauth_cancel);
}
