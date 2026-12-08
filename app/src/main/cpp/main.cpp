// Android NativeActivity entry point: pure C++, no Java/Kotlin code.
#include <android/input.h>
#include <android/log.h>
#include <android/native_activity.h>
#include <android/window.h>
#include <android/native_window.h>
#include <android_native_app_glue.h>
#include <jni.h>

#include <algorithm>
#include <chrono>

#include "game.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "OffroadJeep", __VA_ARGS__)

namespace {

constexpr int kTargetShort = 576;  // render height in pixels (landscape); lower = faster

struct AppState {
  android_app* app = nullptr;
  jeep::Game game;
  bool focused = false;
  bool resumed = false;
  float touchScale = 1.f;  // buffer pixels per screen pixel (render resolution scale)
};

// Sticky immersive mode (hides status + navigation bars) through JNI, no Java classes needed.
void hideSystemUi(android_app* app) {
  JavaVM* vm = app->activity->vm;
  JNIEnv* env = nullptr;
  if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK || !env) return;
  jobject activity = app->activity->clazz;
  jclass actCls = env->GetObjectClass(activity);
  jmethodID getWindow = env->GetMethodID(actCls, "getWindow", "()Landroid/view/Window;");
  jobject window = getWindow ? env->CallObjectMethod(activity, getWindow) : nullptr;
  if (window) {
    jclass winCls = env->GetObjectClass(window);
    jmethodID getDecor = env->GetMethodID(winCls, "getDecorView", "()Landroid/view/View;");
    jobject decor = getDecor ? env->CallObjectMethod(window, getDecor) : nullptr;
    if (decor) {
      jclass viewCls = env->GetObjectClass(decor);
      jmethodID setVis = env->GetMethodID(viewCls, "setSystemUiVisibility", "(I)V");
      // LAYOUT_STABLE | LAYOUT_HIDE_NAVIGATION | LAYOUT_FULLSCREEN | HIDE_NAVIGATION | FULLSCREEN | IMMERSIVE_STICKY
      if (setVis) env->CallVoidMethod(decor, setVis, 0x1706);
      env->DeleteLocalRef(viewCls);
      env->DeleteLocalRef(decor);
    }
    env->DeleteLocalRef(winCls);
    env->DeleteLocalRef(window);
  }
  env->DeleteLocalRef(actCls);
  if (env->ExceptionCheck()) env->ExceptionClear();
}

int32_t onInput(android_app* app, AInputEvent* ev) {
  auto* st = static_cast<AppState*>(app->userData);
  if (AInputEvent_getType(ev) != AINPUT_EVENT_TYPE_MOTION) return 0;
  const int32_t raw = AMotionEvent_getAction(ev);
  const int32_t action = raw & AMOTION_EVENT_ACTION_MASK;
  const size_t idx = static_cast<size_t>((raw & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
  const size_t count = AMotionEvent_getPointerCount(ev);

  auto pid = [&](size_t i) { return AMotionEvent_getPointerId(ev, i); };
  auto px = [&](size_t i) { return AMotionEvent_getX(ev, i) * st->touchScale; };
  auto py = [&](size_t i) { return AMotionEvent_getY(ev, i) * st->touchScale; };

  switch (action) {
    case AMOTION_EVENT_ACTION_DOWN:
    case AMOTION_EVENT_ACTION_POINTER_DOWN:
      st->game.touch(0, pid(idx), px(idx), py(idx));
      break;
    case AMOTION_EVENT_ACTION_MOVE:
      for (size_t i = 0; i < count; ++i) st->game.touch(1, pid(i), px(i), py(i));
      break;
    case AMOTION_EVENT_ACTION_UP:
    case AMOTION_EVENT_ACTION_POINTER_UP:
      st->game.touch(2, pid(idx), px(idx), py(idx));
      break;
    case AMOTION_EVENT_ACTION_CANCEL:
      for (size_t i = 0; i < count; ++i) st->game.touch(2, pid(i), px(i), py(i));
      break;
    default:
      break;
  }
  return 1;
}

void onCmd(android_app* app, int32_t cmd) {
  auto* st = static_cast<AppState*>(app->userData);
  switch (cmd) {
    case APP_CMD_INIT_WINDOW:
      if (app->window) {
        hideSystemUi(app);
        // Render at a lower fixed resolution and let the display hardware scale it up: the biggest
        // single win for smooth frame rates on weak GPUs.
        const int sw = ANativeWindow_getWidth(app->window), sh = ANativeWindow_getHeight(app->window);
        const int longSide = std::max(sw, sh), shortSide = std::min(sw, sh);
        const float scale = shortSide > kTargetShort ? static_cast<float>(kTargetShort) / static_cast<float>(shortSide) : 1.f;
        if (scale < 1.f) {
          const int bw = static_cast<int>(static_cast<float>(sw) * scale), bh = static_cast<int>(static_cast<float>(sh) * scale);
          ANativeWindow_setBuffersGeometry(app->window, bw, bh, 0);
        }
        (void)longSide;
        st->touchScale = scale;
        const int w = ANativeWindow_getWidth(app->window), h = ANativeWindow_getHeight(app->window);
        LOGI("init window %dx%d (screen %dx%d)", w, h, sw, sh);
        if (!st->game.initGraphics(app->window, w, h)) LOGI("graphics init failed");
      }
      break;
    case APP_CMD_TERM_WINDOW:
      st->game.termGraphics();
      break;
    case APP_CMD_GAINED_FOCUS:
      st->focused = true;
      hideSystemUi(app);
      break;
    case APP_CMD_LOST_FOCUS:
      st->focused = false;
      break;
    case APP_CMD_RESUME:
      st->resumed = true;
      st->game.onResume();
      break;
    case APP_CMD_PAUSE:
      st->resumed = false;
      st->game.onPause();
      break;
    default:
      break;
  }
}

}  // namespace

void android_main(android_app* app) {
  AppState st;
  st.app = app;
  app->userData = &st;
  app->onAppCmd = onCmd;
  app->onInputEvent = onInput;
  ANativeActivity_setWindowFlags(app->activity, AWINDOW_FLAG_KEEP_SCREEN_ON | AWINDOW_FLAG_FULLSCREEN, 0);

  using Clock = std::chrono::steady_clock;
  auto last = Clock::now();

  while (!app->destroyRequested) {
    int events = 0;
    android_poll_source* source = nullptr;
    while (ALooper_pollOnce((st.resumed && app->window != nullptr && st.game.hasGraphics()) ? 0 : -1, nullptr, &events, reinterpret_cast<void**>(&source)) >= 0) {
      if (source) source->process(app, source);
      if (app->destroyRequested) break;
    }
    if (app->destroyRequested) break;

    if (st.resumed && app->window != nullptr && st.game.hasGraphics()) {
      const auto now = Clock::now();
      const float dt = std::chrono::duration<float>(now - last).count();
      last = now;
      st.game.frame(dt, ANativeWindow_getWidth(app->window), ANativeWindow_getHeight(app->window));
    } else {
      last = Clock::now();
    }
  }
  st.game.termGraphics();
  app->activity->vm->DetachCurrentThread();
}
