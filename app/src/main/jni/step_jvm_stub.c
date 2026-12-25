#include <jni.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <android/log.h>
#include "jar_reader.h"

#define TAG "JVMStub"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)

#define PATH_BUF 1024
#define LD_PATH_BUF 8192
#define PORT_STR_BUF 16
#define OPT_PORT_BUF 64
#define OPT_PATH_BUF 1024
#define OPT_CLASSPATH_BUF 32768

#define ERR_BAD_JRE_DIR (-10)
#define ERR_BAD_CLASS_PATH (-11)
#define ERR_BAD_WAR_PATH (-12)
#define ERR_DLOPEN (-1)
#define ERR_DLSYM (-2)
#define ERR_FIND_CLASS (-3)
#define ERR_FIND_METHOD (-4)
#define ERR_JVM_EXCEPTION (-5)
#define ERR_OOM (-6)
#define ERR_AFTER_JVM_CREATED (-7)

typedef jint (*JNI_CreateJavaVM_t)(JavaVM **pvm, void **penv, void *args);

JNIEXPORT jint JNICALL
Java_com_eratverbum_stepbible_JVMStub_startServer(
    JNIEnv *env, jclass clazz,
    jstring jre_dir, jstring class_path,
    jstring war_path, jint port) {

    const char *c_jre_dir = NULL;
    const char *c_class_path = NULL;
    const char *c_war_path = NULL;
    void *libjvm = NULL;
    JavaVM *jvm = NULL;
    int jvm_created = 0;
    int result = -99;

    c_jre_dir = (*env)->GetStringUTFChars(env, jre_dir, NULL);
    if (!c_jre_dir) { result = ERR_BAD_JRE_DIR; goto cleanup; }
    c_class_path = (*env)->GetStringUTFChars(env, class_path, NULL);
    if (!c_class_path) { result = ERR_BAD_CLASS_PATH; goto cleanup; }

    c_war_path = (*env)->GetStringUTFChars(env, war_path, NULL);
    if (!c_war_path) { result = ERR_BAD_WAR_PATH; goto cleanup; }

    char libjvm_path[PATH_BUF];
    snprintf(libjvm_path, sizeof(libjvm_path), "%s/lib/server/libjvm.so", c_jre_dir);

    char ld_path[LD_PATH_BUF];
    char *ld_orig = getenv("LD_LIBRARY_PATH");
    snprintf(ld_path, sizeof(ld_path),
             "%s/lib:%s/lib/server:%s",
             c_jre_dir, c_jre_dir, ld_orig ? ld_orig : "");
    setenv("LD_LIBRARY_PATH", ld_path, 1);
    setenv("JAVA_HOME", c_jre_dir, 1);

    libjvm = dlopen(libjvm_path, RTLD_NOW | RTLD_GLOBAL);
    if (!libjvm) { LOGE("dlopen libjvm failed: %s", dlerror()); result = ERR_DLOPEN; goto cleanup; }

    // Preload only essential JRE libs needed for classloader-namespace workaround
    // libnet.so and libnio.so are needed by Tomcat's NIO connector
    {
        int count = 0;
        int fail_count = 0;
        const char *essential_libs[] = { "libnet.so", "libnio.so", "libjava.so", "libzip.so", NULL };
        for (int i = 0; essential_libs[i]; i++) {
            char libfile[PATH_BUF];
            snprintf(libfile, sizeof(libfile), "%s/lib/%s", c_jre_dir, essential_libs[i]);
            if (dlopen(libfile, RTLD_NOW | RTLD_GLOBAL)) {
                count++;
            } else {
                fail_count++;
            }
        }
        LOGI("Preloaded %d essential JRE libs (%d failed)", count, fail_count);
    }

    JNI_CreateJavaVM_t JNI_CreateJavaVM = (JNI_CreateJavaVM_t)dlsym(libjvm, "JNI_CreateJavaVM");
    if (!JNI_CreateJavaVM) { LOGE("dlsym JNI_CreateJavaVM failed: %s", dlerror()); result = ERR_DLSYM; goto cleanup; }

    char port_str[PORT_STR_BUF];
    snprintf(port_str, sizeof(port_str), "%d", port);

    char opt_classpath[OPT_CLASSPATH_BUF];
    snprintf(opt_classpath, sizeof(opt_classpath), "-Djava.class.path=%s", c_class_path);

    char opt_war_path[OPT_PATH_BUF];
    snprintf(opt_war_path, sizeof(opt_war_path), "-Dstep.war.path=%s", c_war_path);

    char opt_port[OPT_PORT_BUF];
    snprintf(opt_port, sizeof(opt_port), "-Dstep.war.port=%s", port_str);

    char opt_tmpdir[OPT_PATH_BUF];
    snprintf(opt_tmpdir, sizeof(opt_tmpdir), "-Djava.io.tmpdir=%s/tmp", c_jre_dir);

    char opt_userhome[OPT_PATH_BUF];
    char app_home[PATH_BUF];
    {
        snprintf(app_home, sizeof(app_home), "%s", c_jre_dir);
        char *p = strrchr(app_home, '/');
        if (p && strcmp(p, "/jre") == 0) *p = '\0';
        snprintf(opt_userhome, sizeof(opt_userhome), "-Duser.home=%s", app_home);
    }

    char opt_library_path[OPT_PATH_BUF];
    snprintf(opt_library_path, sizeof(opt_library_path), "-Djava.library.path=%s/lib", c_jre_dir);

    JavaVMOption options[] = {
        { opt_classpath, NULL },
        { opt_war_path, NULL },
        { opt_port, NULL },
        { "-Dstep.war.context=", NULL },
        { "-Dstep.jetty=true", NULL },
        { "-Djava.locale.providers=COMPAT,SPI", NULL },
        { "-Djava.awt.headless=true", NULL },
        { opt_tmpdir, NULL },
        { opt_userhome, NULL },
        { opt_library_path, NULL },
        { "-Djava.security.manager=allow", NULL },
        { "-Xmx256m", NULL },
        { "-Xss512k", NULL },
        { "-XX:+UseSerialGC", NULL },
        { "-XX:ReservedCodeCacheSize=64m", NULL },
        { "-XX:MaxMetaspaceSize=128m", NULL },
        { "--add-opens=java.base/java.lang=ALL-UNNAMED", NULL },
        { "--add-opens=java.base/java.io=ALL-UNNAMED", NULL },
        { "--add-opens=java.base/java.util=ALL-UNNAMED", NULL },
        { "--add-opens=java.base/sun.net.www.protocol.jar=ALL-UNNAMED", NULL },
    };

    JavaVMInitArgs vm_args;
    vm_args.version = 0x000a0000;
    vm_args.nOptions = sizeof(options) / sizeof(options[0]);
    vm_args.options = options;
    vm_args.ignoreUnrecognized = JNI_TRUE;

    JNIEnv *jni_env;
    jint ret = JNI_CreateJavaVM(&jvm, (void**)&jni_env, &vm_args);
    if (ret != JNI_OK) { LOGE("JNI_CreateJavaVM failed: %d", ret); result = ret; goto cleanup; }
    jvm_created = 1;

    LOGI("JVM created");

    // Write diagnostic info to app-private storage
    char diag_file[PATH_BUF];
    snprintf(diag_file, sizeof(diag_file), "%s/step-jvm-crash.log", app_home);
    FILE *diag = fopen(diag_file, "a");
    if (diag) { fprintf(diag, "=== JNI: JVM created ===\n"); fflush(diag); }

    // Get the system classloader from the embedded JVM
    jclass cl_cls = (*jni_env)->FindClass(jni_env, "java/lang/ClassLoader");
    jmethodID get_system_cl = (*jni_env)->GetStaticMethodID(jni_env, cl_cls,
        "getSystemClassLoader", "()Ljava/lang/ClassLoader;");
    jobject system_cl = (*jni_env)->CallStaticObjectMethod(jni_env, cl_cls, get_system_cl);
    if ((*jni_env)->ExceptionCheck(jni_env)) {
        (*jni_env)->ExceptionClear(jni_env);
        if (diag) { fprintf(diag, "JNI: getSystemClassLoader FAILED\n"); fflush(diag); fclose(diag); }
        result = ERR_FIND_CLASS; goto cleanup;
    }
    if (diag) { fprintf(diag, "JNI: system classloader=%p\n", (void*)system_cl); fflush(diag); }

    // Read StepServerLauncher.class directly from step_bootstrap.jar using C file I/O
    // This bypasses URLClassLoader entirely, avoiding the libnet.so / classloader-namespace issue
    char bootstrap_jar[PATH_BUF];
    // c_jre_dir is e.g. /data/user/0/.../files/jre, so step/ is one level up
    {
        char step_dir[PATH_BUF];
        snprintf(step_dir, sizeof(step_dir), "%s", c_jre_dir);
        char *p = strrchr(step_dir, '/');
        if (p) *p = '\0';
        snprintf(bootstrap_jar, sizeof(bootstrap_jar), "%s/step/step_bootstrap.jar", step_dir);
    }

    uint32_t class_bytes_len = 0;
    uint8_t *class_bytes = jar_read_class(bootstrap_jar,
        "com/eratverbum/stepbible/bootstrap/StepServerLauncher.class", &class_bytes_len);
    if (!class_bytes) {
        if (diag) { fprintf(diag, "JNI: FAILED to read StepServerLauncher.class from %s\n", bootstrap_jar); fflush(diag); fclose(diag); }
        result = ERR_FIND_CLASS; goto cleanup;
    }
    if (diag) { fprintf(diag, "JNI: Read StepServerLauncher.class (%u bytes) from %s\n", class_bytes_len, bootstrap_jar); fflush(diag); }

    // Use DefineClass to inject the class directly into the JVM
    jclass launcher_cls = (*jni_env)->DefineClass(jni_env,
        "com/eratverbum/stepbible/bootstrap/StepServerLauncher",
        system_cl, (const jbyte *)class_bytes, class_bytes_len);
    free(class_bytes);
    if ((*jni_env)->ExceptionCheck(jni_env)) {
        jthrowable exc = (*jni_env)->ExceptionOccurred(jni_env);
        (*jni_env)->ExceptionClear(jni_env);
        if (exc && diag) {
            jclass throwable_cls = (*jni_env)->FindClass(jni_env, "java/lang/Throwable");
            if (throwable_cls) {
                jmethodID to_string = (*jni_env)->GetMethodID(jni_env, throwable_cls, "toString", "()Ljava/lang/String;");
                if (to_string) {
                    jstring exc_str = (jstring)(*jni_env)->CallObjectMethod(jni_env, exc, to_string);
                    if (exc_str) {
                        const char *exc_cstr = (*jni_env)->GetStringUTFChars(jni_env, exc_str, NULL);
                        if (exc_cstr) {
                            fprintf(diag, "JNI: DefineClass EXCEPTION: %s\n", exc_cstr);
                            (*jni_env)->ReleaseStringUTFChars(jni_env, exc_str, exc_cstr);
                        }
                        (*jni_env)->DeleteLocalRef(jni_env, exc_str);
                    }
                }
                if ((*jni_env)->ExceptionCheck(jni_env)) (*jni_env)->ExceptionClear(jni_env);
                (*jni_env)->DeleteLocalRef(jni_env, throwable_cls);
            }
            fflush(diag);
        }
        if (exc) (*jni_env)->DeleteLocalRef(jni_env, exc);
        if (diag) { fclose(diag); }
        result = ERR_FIND_CLASS; goto cleanup;
    }
    if (!launcher_cls) {
        if (diag) { fprintf(diag, "JNI: DefineClass returned NULL\n"); fflush(diag); fclose(diag); }
        result = ERR_FIND_CLASS; goto cleanup;
    }
    if (diag) { fprintf(diag, "JNI: StepServerLauncher loaded via DefineClass OK!\n"); fflush(diag); }

    // Pre-trigger InetAddress class initialization BEFORE main() runs.
    // This loads libnet.so in the boot classloader context, preventing the
    // "already loaded in another classloader" error when STEPTomcatServer
    // later triggers InetAddress.<clinit>.
    {
        jclass class_cls = (*jni_env)->FindClass(jni_env, "java/lang/Class");
        jmethodID forName = (*jni_env)->GetStaticMethodID(jni_env, class_cls,
            "forName", "(Ljava/lang/String;)Ljava/lang/Class;");
        jstring inet_name = (*jni_env)->NewStringUTF(jni_env, "java.net.InetAddress");
        if (diag) { fprintf(diag, "JNI: Pre-triggering InetAddress class init...\n"); fflush(diag); }
        (*jni_env)->CallStaticObjectMethod(jni_env, class_cls, forName, inet_name);
        if ((*jni_env)->ExceptionCheck(jni_env)) {
            (*jni_env)->ExceptionClear(jni_env);
            if (diag) { fprintf(diag, "JNI: InetAddress init failed (non-fatal)\n"); fflush(diag); }
        } else {
            if (diag) { fprintf(diag, "JNI: InetAddress init OK\n"); fflush(diag); }
        }

        // Also pre-trigger FileSystems.getDefault() which loads libnio.so (which needs libnet.so)
        if (diag) { fprintf(diag, "JNI: Pre-triggering FileSystems init...\n"); fflush(diag); }
        jclass fs_cls = (*jni_env)->FindClass(jni_env, "java/nio/file/FileSystems");
        if (fs_cls) {
            jmethodID get_default = (*jni_env)->GetStaticMethodID(jni_env, fs_cls,
                "getDefault", "()Ljava/nio/file/FileSystem;");
            if (get_default) {
                (*jni_env)->CallStaticObjectMethod(jni_env, fs_cls, get_default);
                if ((*jni_env)->ExceptionCheck(jni_env)) {
                    (*jni_env)->ExceptionClear(jni_env);
                    if (diag) { fprintf(diag, "JNI: FileSystems init failed (non-fatal)\n"); fflush(diag); }
                } else {
                    if (diag) { fprintf(diag, "JNI: FileSystems init OK\n"); fflush(diag); }
                }
            }
        }
        (*jni_env)->ExceptionClear(jni_env);
    }

    jmethodID launcher_main = (*jni_env)->GetStaticMethodID(jni_env, launcher_cls,
        "main", "([Ljava/lang/String;)V");
    if (!launcher_main) { LOGE("GetStaticMethodID launcher.main failed"); result = ERR_FIND_METHOD; goto cleanup; }

    jclass str_cls = (*jni_env)->FindClass(jni_env, "java/lang/String");
    if (!str_cls) { LOGE("FindClass java/lang/String failed"); result = ERR_FIND_CLASS; goto cleanup; }
    jobjectArray empty_args = (*jni_env)->NewObjectArray(jni_env, 0, str_cls, NULL);
    if (!empty_args) { LOGE("NewObjectArray failed (OOM)"); result = ERR_OOM; goto cleanup; }

    LOGI("Calling StepServerLauncher.main...");
    (*jni_env)->CallStaticVoidMethod(jni_env, launcher_cls, launcher_main, empty_args);

    if ((*jni_env)->ExceptionCheck(jni_env)) {
        jthrowable exc = (*jni_env)->ExceptionOccurred(jni_env);
        (*jni_env)->ExceptionClear(jni_env);
        if (exc) {
            jclass exc_cls = (*jni_env)->GetObjectClass(jni_env, exc);
            if (exc_cls) {
                jmethodID get_msg = (*jni_env)->GetMethodID(jni_env, exc_cls, "getMessage", "()Ljava/lang/String;");
                if (get_msg) {
                    jstring msg = (jstring)(*jni_env)->CallObjectMethod(jni_env, exc, get_msg);
                    if (msg) {
                        const char *msg_str = (*jni_env)->GetStringUTFChars(jni_env, msg, NULL);
                        if (msg_str) {
                            LOGE("Message: %s", msg_str);
                            if (diag) { fprintf(diag, "JNI: Message: %s\n", msg_str); fflush(diag); }
                            (*jni_env)->ReleaseStringUTFChars(jni_env, msg, msg_str);
                        }
                        (*jni_env)->DeleteLocalRef(jni_env, msg);
                    }
                }
                if ((*jni_env)->ExceptionCheck(jni_env)) (*jni_env)->ExceptionClear(jni_env);

                jmethodID get_stack = (*jni_env)->GetMethodID(jni_env, exc_cls, "toString", "()Ljava/lang/String;");
                if (get_stack) {
                    jstring stack = (jstring)(*jni_env)->CallObjectMethod(jni_env, exc, get_stack);
                    if (stack) {
                        const char *stack_str = (*jni_env)->GetStringUTFChars(jni_env, stack, NULL);
                        if (stack_str) {
                            LOGE("Exception: %s", stack_str);
                            if (diag) { fprintf(diag, "JNI: Exception: %s\n", stack_str); fflush(diag); }
                            (*jni_env)->ReleaseStringUTFChars(jni_env, stack, stack_str);
                        }
                        (*jni_env)->DeleteLocalRef(jni_env, stack);
                    }
                }
                if ((*jni_env)->ExceptionCheck(jni_env)) (*jni_env)->ExceptionClear(jni_env);
                (*jni_env)->DeleteLocalRef(jni_env, exc_cls);
            }
            (*jni_env)->DeleteLocalRef(jni_env, exc);
        }
        if (diag) { fflush(diag); fclose(diag); diag = NULL; }
        result = ERR_JVM_EXCEPTION;
    } else {
        LOGI("StepServerLauncher.main returned");
        result = 0;
    }

cleanup:
    if (libjvm && !jvm_created) {
        dlclose(libjvm);
    }
    if (jvm_created && result != 0) {
        result = ERR_AFTER_JVM_CREATED;
    }
    if (c_jre_dir)  (*env)->ReleaseStringUTFChars(env, jre_dir, c_jre_dir);
    if (c_class_path) (*env)->ReleaseStringUTFChars(env, class_path, c_class_path);
    if (c_war_path)  (*env)->ReleaseStringUTFChars(env, war_path, c_war_path);
    return result;
}
