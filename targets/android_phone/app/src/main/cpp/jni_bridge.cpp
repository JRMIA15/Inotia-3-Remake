#include "android_engine.hpp"

#include <android/log.h>
#include <exception>
#include <jni.h>
#include <mutex>
#include <string>

#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "Inotia3Native", __VA_ARGS__)

namespace {

inotia3::android::AndroidEngine gEngine;
JavaVM* gJvm = nullptr;
std::mutex gBridgeMtx;
jobject gBridgeObj = nullptr;

jmethodID gMidSoundCreate = nullptr;
jmethodID gMidSoundPlay = nullptr;
jmethodID gMidSoundPause = nullptr;
jmethodID gMidSoundResume = nullptr;
jmethodID gMidSoundStop = nullptr;
jmethodID gMidSoundDestroy = nullptr;
jmethodID gMidSoundVolume = nullptr;
jmethodID gMidSoundSetVolume = nullptr;
jmethodID gMidSoundStreamVolume = nullptr;
jmethodID gMidSoundStopAll = nullptr;
jmethodID gMidAmbientPlay = nullptr;
jmethodID gMidAmbientStop = nullptr;
jmethodID gMidReimport = nullptr;

JNIEnv* getEnv(bool& didAttach) {
    didAttach = false;
    if (!gJvm) return nullptr;
    JNIEnv* env = nullptr;
    if (gJvm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        if (gJvm->AttachCurrentThread(&env, nullptr) != JNI_OK) return nullptr;
        didAttach = true;
    }
    return env;
}

void clearJniException(JNIEnv* e) {
    if (e && e->ExceptionCheck()) {
        e->ExceptionDescribe();
        e->ExceptionClear();
    }
}

void releaseEnv(bool didAttach) {
    if (didAttach && gJvm) gJvm->DetachCurrentThread();
}

std::string toStdString(JNIEnv* env, jstring s) {
    if (!s) return {};
    const char* c = env->GetStringUTFChars(s, nullptr);
    std::string out(c ? c : "");
    if (c) env->ReleaseStringUTFChars(s, c);
    return out;
}

} // namespace

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void*) {
    gJvm = vm;
    return JNI_VERSION_1_6;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_inotia3_engine_NativeEngine_nativeInit(JNIEnv* env, jobject thiz,
                                                jstring hleDir, jstring resDir, jstring saveDir) {
    try {
        {
            std::lock_guard<std::mutex> lock(gBridgeMtx);
            if (gBridgeObj) {
                env->DeleteGlobalRef(gBridgeObj);
                gBridgeObj = nullptr;
            }
            gBridgeObj = env->NewGlobalRef(thiz);
            jclass cls = env->GetObjectClass(thiz);
            gMidSoundCreate = env->GetMethodID(cls, "onSoundCreate", "(ILjava/lang/String;Z)V");
            gMidSoundPlay = env->GetMethodID(cls, "onSoundPlay", "(II)V");
            gMidSoundPause = env->GetMethodID(cls, "onSoundPause", "(I)V");
            gMidSoundResume = env->GetMethodID(cls, "onSoundResume", "(I)V");
            gMidSoundStop = env->GetMethodID(cls, "onSoundStop", "(I)V");
            gMidSoundDestroy = env->GetMethodID(cls, "onSoundDestroy", "(I)V");
            gMidSoundVolume = env->GetMethodID(cls, "onSoundVolume", "(I)V");
            gMidSoundSetVolume = env->GetMethodID(cls, "onSoundSetVolume", "(II)V");
            gMidSoundStreamVolume = env->GetMethodID(cls, "onSoundStreamVolume", "(IZ)V");
            gMidSoundStopAll = env->GetMethodID(cls, "onSoundStopAll", "(Z)V");
            gMidAmbientPlay = env->GetMethodID(cls, "onAmbientPlay", "(Ljava/lang/String;)V");
            gMidAmbientStop = env->GetMethodID(cls, "onAmbientStop", "()V");
            gMidReimport = env->GetMethodID(cls, "onReimportRequested", "()V");
            clearJniException(env);
        }

        inotia3::android::AudioCallbacks cbs;
        cbs.onCreate = [](int id, const std::string& name, bool isStreaming) {
            bool a = false; JNIEnv* e = getEnv(a);
            if (e && gBridgeObj && gMidSoundCreate) {
                jstring jn = e->NewStringUTF(name.c_str());
                e->CallVoidMethod(gBridgeObj, gMidSoundCreate, id, jn, static_cast<jboolean>(isStreaming));
                clearJniException(e);
                e->DeleteLocalRef(jn);
            }
            releaseEnv(a);
        };
        cbs.onPlay = [](int id, int repeat) {
            bool a = false; JNIEnv* e = getEnv(a);
            if (e && gBridgeObj && gMidSoundPlay) {
                e->CallVoidMethod(gBridgeObj, gMidSoundPlay, id, repeat);
                clearJniException(e);
            }
            releaseEnv(a);
        };
        cbs.onPause = [](int id) {
            bool a = false; JNIEnv* e = getEnv(a);
            if (e && gBridgeObj && gMidSoundPause) {
                e->CallVoidMethod(gBridgeObj, gMidSoundPause, id);
                clearJniException(e);
            }
            releaseEnv(a);
        };
        cbs.onResume = [](int id) {
            bool a = false; JNIEnv* e = getEnv(a);
            if (e && gBridgeObj && gMidSoundResume) {
                e->CallVoidMethod(gBridgeObj, gMidSoundResume, id);
                clearJniException(e);
            }
            releaseEnv(a);
        };
        cbs.onStop = [](int id) {
            bool a = false; JNIEnv* e = getEnv(a);
            if (e && gBridgeObj && gMidSoundStop) {
                e->CallVoidMethod(gBridgeObj, gMidSoundStop, id);
                clearJniException(e);
            }
            releaseEnv(a);
        };
        cbs.onDestroy = [](int id) {
            bool a = false; JNIEnv* e = getEnv(a);
            if (e && gBridgeObj && gMidSoundDestroy) {
                e->CallVoidMethod(gBridgeObj, gMidSoundDestroy, id);
                clearJniException(e);
            }
            releaseEnv(a);
        };
        cbs.onVolume = [](int vol) {
            bool a = false; JNIEnv* e = getEnv(a);
            if (e && gBridgeObj && gMidSoundVolume) {
                e->CallVoidMethod(gBridgeObj, gMidSoundVolume, vol);
                clearJniException(e);
            }
            releaseEnv(a);
        };
        cbs.onSetVolume = [](int id, int vol) {
            bool a = false; JNIEnv* e = getEnv(a);
            if (e && gBridgeObj && gMidSoundSetVolume) {
                e->CallVoidMethod(gBridgeObj, gMidSoundSetVolume, id, vol);
                clearJniException(e);
            }
            releaseEnv(a);
        };
        cbs.onStreamVolume = [](int vol, bool isStreaming) {
            bool a = false; JNIEnv* e = getEnv(a);
            if (e && gBridgeObj && gMidSoundStreamVolume) {
                e->CallVoidMethod(gBridgeObj, gMidSoundStreamVolume, vol, static_cast<jboolean>(isStreaming));
                clearJniException(e);
            }
            releaseEnv(a);
        };
        cbs.onStopAll = [](bool isStreaming) {
            bool a = false; JNIEnv* e = getEnv(a);
            if (e && gBridgeObj && gMidSoundStopAll) {
                e->CallVoidMethod(gBridgeObj, gMidSoundStopAll, static_cast<jboolean>(isStreaming));
                clearJniException(e);
            }
            releaseEnv(a);
        };
        cbs.onPlayAmbient = [](const std::string& name) {
            bool a = false; JNIEnv* e = getEnv(a);
            if (e && gBridgeObj && gMidAmbientPlay) {
                jstring jn = e->NewStringUTF(name.c_str());
                e->CallVoidMethod(gBridgeObj, gMidAmbientPlay, jn);
                clearJniException(e);
                e->DeleteLocalRef(jn);
            }
            releaseEnv(a);
        };
        cbs.onStopAmbient = []() {
            bool a = false; JNIEnv* e = getEnv(a);
            if (e && gBridgeObj && gMidAmbientStop) {
                e->CallVoidMethod(gBridgeObj, gMidAmbientStop);
                clearJniException(e);
            }
            releaseEnv(a);
        };
        cbs.onReimportRequest = []() {
            bool a = false; JNIEnv* e = getEnv(a);
            if (e && gBridgeObj && gMidReimport) {
                e->CallVoidMethod(gBridgeObj, gMidReimport);
                clearJniException(e);
            }
            releaseEnv(a);
        };

        std::string err;
        bool ok = gEngine.init(toStdString(env, hleDir), toStdString(env, resDir), toStdString(env, saveDir), cbs, &err);
        if (!ok) LOGE("nativeInit failed: %s", err.c_str());
        return ok ? JNI_TRUE : JNI_FALSE;
    } catch (const std::exception& ex) {
        LOGE("nativeInit exception: %s", ex.what());
        return JNI_FALSE;
    } catch (...) {
        LOGE("nativeInit unknown exception");
        return JNI_FALSE;
    }
}

extern "C" JNIEXPORT void JNICALL Java_com_inotia3_engine_NativeEngine_nativeOnSurfaceCreated(JNIEnv*, jobject) {
    try { gEngine.onSurfaceCreated(); } catch (const std::exception& ex) { LOGE("onSurfaceCreated: %s", ex.what()); } catch (...) {}
}

extern "C" JNIEXPORT void JNICALL
Java_com_inotia3_engine_NativeEngine_nativeOnSurfaceChanged(JNIEnv*, jobject,
                                                            jint w, jint h, jint sl, jint st, jint sr, jint sb, jfloat density) {
    try { gEngine.onSurfaceChanged(w, h, sl, st, sr, sb, density); } catch (const std::exception& ex) { LOGE("onSurfaceChanged: %s", ex.what()); } catch (...) {}
}

extern "C" JNIEXPORT void JNICALL Java_com_inotia3_engine_NativeEngine_nativeOnContextLost(JNIEnv*, jobject) {
    try { gEngine.onContextLost(); } catch (...) {}
}

extern "C" JNIEXPORT jint JNICALL Java_com_inotia3_engine_NativeEngine_nativeOnDrawFrame(JNIEnv*, jobject, jint targetFps, jint savedScale) {
    try { return gEngine.onDrawFrame(targetFps,savedScale); } catch (const std::exception& ex) { LOGE("onDrawFrame: %s", ex.what()); } catch (...) {}
    return 0;
}

extern "C" JNIEXPORT void JNICALL
Java_com_inotia3_engine_NativeEngine_nativeOnTouch(JNIEnv*, jobject, jint pointerId, jint action, jfloat x, jfloat y) {
    try { gEngine.onTouch(pointerId, action, x, y); } catch (const std::exception& ex) { LOGE("onTouch: %s", ex.what()); } catch (...) {}
}

extern "C" JNIEXPORT void JNICALL
Java_com_inotia3_engine_NativeEngine_nativeOnKey(JNIEnv*, jobject, jint keyCode, jboolean down) {
    try { gEngine.onKey(keyCode, down == JNI_TRUE); } catch (const std::exception& ex) { LOGE("onKey: %s", ex.what()); } catch (...) {}
}

extern "C" JNIEXPORT void JNICALL
Java_com_inotia3_engine_NativeEngine_nativeOnAnalog(JNIEnv*, jobject, jfloat lx, jfloat ly) {
    try { gEngine.onAnalog(lx, ly); } catch (const std::exception& ex) { LOGE("onAnalog: %s", ex.what()); } catch (...) {}
}

extern "C" JNIEXPORT void JNICALL Java_com_inotia3_engine_NativeEngine_nativeOnPause(JNIEnv*, jobject) {
    try { gEngine.onPause(); } catch (...) {}
}

extern "C" JNIEXPORT void JNICALL Java_com_inotia3_engine_NativeEngine_nativeOnResume(JNIEnv*, jobject) {
    try { gEngine.onResume(); } catch (...) {}
}

extern "C" JNIEXPORT void JNICALL Java_com_inotia3_engine_NativeEngine_nativeShutdown(JNIEnv* env, jobject) {
    try { gEngine.shutdown(); } catch (...) {}
    std::lock_guard<std::mutex> lock(gBridgeMtx);
    if (gBridgeObj) {
        env->DeleteGlobalRef(gBridgeObj);
        gBridgeObj = nullptr;
    }
}
