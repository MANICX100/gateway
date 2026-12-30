#include <android/native_activity.h>
#include "fallback.h"

static jmethodID method(JNIEnv *env, const char *owner, const char *name, const char *type) {
    jclass c = (*env)->FindClass(env, owner);
    return c ? (*env)->GetMethodID(env, c, name, type) : 0;
}

// Clears any pending exception and reports whether there was one.
static int failed(JNIEnv *env) {
    if (!(*env)->ExceptionCheck(env)) return 0;
    (*env)->ExceptionClear(env);
    return 1;
}

// Writes the IPv4 default gateway of one network. Carrier gateways serve no
// router page, so mobile data is skipped.
static int network_gateway(JNIEnv *env, jobject manager, jobject network, unsigned char *ip) {
#define CALL(kind, object, owner, name, type, ...) \
    (m = method(env, owner, name, type), \
     m ? (*env)->Call##kind##Method(env, object, m, ##__VA_ARGS__) : 0)
#define MANAGER "android/net/ConnectivityManager"
    jmethodID m;
    jobject caps = CALL(Object, manager, MANAGER, "getNetworkCapabilities",
        "(Landroid/net/Network;)Landroid/net/NetworkCapabilities;", network);
    if (failed(env) || !caps) return 0;
    const jint cellular = 0;
    jboolean mobile = CALL(Boolean, caps, "android/net/NetworkCapabilities", "hasTransport",
        "(I)Z", cellular);
    if (failed(env) || mobile) return 0;
    jobject link = CALL(Object, manager, MANAGER, "getLinkProperties",
        "(Landroid/net/Network;)Landroid/net/LinkProperties;", network);
    if (failed(env) || !link) return 0;
    jobject routes = CALL(Object, link, "android/net/LinkProperties", "getRoutes",
        "()Ljava/util/List;");
    if (failed(env) || !routes) return 0;
    jint count = CALL(Int, routes, "java/util/List", "size", "()I");
    if (failed(env)) return 0;
    for (jint i = 0; i < count; ++i) {
        jobject route = CALL(Object, routes, "java/util/List", "get", "(I)Ljava/lang/Object;", i);
        if (failed(env) || !route) continue;
        jboolean is_default = CALL(Boolean, route, "android/net/RouteInfo", "isDefaultRoute", "()Z");
        if (failed(env) || !is_default) continue;
        jobject hop = CALL(Object, route, "android/net/RouteInfo", "getGateway",
            "()Ljava/net/InetAddress;");
        if (failed(env) || !hop) continue;
        jbyteArray bytes = CALL(Object, hop, "java/net/InetAddress", "getAddress", "()[B");
        if (failed(env) || !bytes || (*env)->GetArrayLength(env, bytes) != 4) continue;
        (*env)->GetByteArrayRegion(env, bytes, 0, 4, (jbyte *)ip);
        if (ip[0] | ip[1] | ip[2] | ip[3]) return 1;
    }
    return 0;
}

static int default_gateway(JNIEnv *env, jobject activity, unsigned char *ip) {
    jmethodID m;
    jstring service = (*env)->NewStringUTF(env, "connectivity");
    jobject manager = CALL(Object, activity, "android/content/Context", "getSystemService",
        "(Ljava/lang/String;)Ljava/lang/Object;", service);
    if (failed(env) || !manager) return 0;
    // Android 5 lacks getActiveNetwork and goes straight to the full list.
    jobject active = CALL(Object, manager, MANAGER, "getActiveNetwork", "()Landroid/net/Network;");
    if (!failed(env) && active && network_gateway(env, manager, active, ip)) return 1;
    // The active network can be mobile data or a VPN while Wi-Fi is connected.
    jobjectArray all = CALL(Object, manager, MANAGER, "getAllNetworks", "()[Landroid/net/Network;");
    if (failed(env) || !all) return 0;
    for (jsize i = 0, n = (*env)->GetArrayLength(env, all); i < n; ++i) {
        jobject network = (*env)->GetObjectArrayElement(env, all, i);
        if (network && network_gateway(env, manager, network, ip)) return 1;
    }
    return 0;
}

static void open_url(JNIEnv *env, jobject activity, const char *url) {
    jmethodID m;
    jclass uri = (*env)->FindClass(env, "android/net/Uri");
    jclass intent = (*env)->FindClass(env, "android/content/Intent");
    if (!uri || !intent) return;
    jmethodID parse = (*env)->GetStaticMethodID(env, uri, "parse",
        "(Ljava/lang/String;)Landroid/net/Uri;");
    jmethodID init = (*env)->GetMethodID(env, intent, "<init>",
        "(Ljava/lang/String;Landroid/net/Uri;)V");
    if (!parse || !init) return;
    jobject target = (*env)->CallStaticObjectMethod(env, uri, parse, (*env)->NewStringUTF(env, url));
    if ((*env)->ExceptionCheck(env)) return;
    jobject view = (*env)->NewObject(env, intent, init,
        (*env)->NewStringUTF(env, "android.intent.action.VIEW"), target);
    if (!view) return;
    const jint new_task = 0x10000000;
    CALL(Object, view, "android/content/Intent", "addFlags", "(I)Landroid/content/Intent;", new_task);
    if ((*env)->ExceptionCheck(env)) return;
    m = method(env, "android/app/Activity", "startActivity", "(Landroid/content/Intent;)V");
    if (m) (*env)->CallVoidMethod(env, activity, m, view);
}

__attribute__((visibility("default")))
void ANativeActivity_onCreate(ANativeActivity *activity, void *state, size_t size) {
    (void)state;
    (void)size;
    JNIEnv *env = activity->env;
    unsigned char ip[4];
    char buffer[URL_SIZE];
    const char *url = default_gateway(env, activity->clazz, ip) ? format_url(buffer, ip)
                                                               : fallback_url(buffer);
    open_url(env, activity->clazz, url);
    failed(env);
    // Theme.NoDisplay needs finish() before onCreate returns. ANativeActivity_finish is deferred.
    jmethodID finish = method(env, "android/app/Activity", "finish", "()V");
    if (finish) (*env)->CallVoidMethod(env, activity->clazz, finish);
}
