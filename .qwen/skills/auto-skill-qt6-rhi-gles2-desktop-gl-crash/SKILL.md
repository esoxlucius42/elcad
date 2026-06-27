---
name: qt6-rhi-gles2-desktop-gl-crash
description: Fix QRhiGles2 crash when using QOpenGLWidget with desktop OpenGL in Qt6
source: auto-skill
extracted_at: '2026-06-24T19:19:15.857Z'
---

# Fix: Qt6 QRhiGles2 failed to make context current → segfault

## Symptom

```
[Qt] QRhiGles2: Failed to make context current. Expect bad things to happen.
[Qt] Failed to create QRhi for QBackingStoreRhiSupport
Segmentation fault (core dumped)
```

## Root cause

Qt6 defaults the RHI backend to GLES2. When the app uses `QOpenGLWidget` with a desktop OpenGL 3.3 context, the GLES2 backend cannot make the context current and crashes.

## Fix

Force the Qt RHI backend to desktop GL **before** `QApplication` is constructed:

```cpp
// In main.cpp, before QApplication(appargc, appargv):
if (qgetenv("QT_RHI_BACKEND").isEmpty())
{
    qputenv("QT_RHI_BACKEND", "gl");
}
```

Also honour any explicit `QT_QPA_PLATFORM` the user may have set:

```cpp
// If on Wayland and no explicit QT_QPA_PLATFORM, force X11 for desktop GL:
if (qgetenv("QT_QPA_PLATFORM").isEmpty() && !qgetenv("WAYLAND_DISPLAY").isEmpty())
{
    qputenv("QT_QPA_PLATFORM", "xcb");
}
```

## Why this works

- `QT_RHI_BACKEND=gl` tells Qt RHI to use the desktop OpenGL backend instead of GLES2.
- The QRhiGles2 warning may still appear during platform plugin init (Qt probes GLES2 first), but it falls back gracefully — no crash.
- Setting it via `qputenv()` in C++ ensures it takes effect even if the user hasn't exported the env var.

## When to apply

Any Qt6 project that uses `QOpenGLWidget` or `QOpenGLFunctions_3_3_Core` with a desktop OpenGL context. Does **not** apply to Qt6 projects using `QQuickWidget`, `QQuickRenderControl`, or Vulkan/DX12 backends.
