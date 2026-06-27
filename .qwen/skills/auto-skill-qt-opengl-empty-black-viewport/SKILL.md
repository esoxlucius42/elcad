---
name: qt-opengl-empty-black-viewport
description: Diagnose why a Qt6 OpenGL viewport shows an empty black/dark window with no visible content
source: auto-skill
extracted_at: '2026-06-24T19:48:36.157Z'
---

# Diagnose: Qt6 OpenGL viewport shows empty black/dark window

## Symptom

App runs without crashing but the viewport is a solid dark/black color with no visible content — no grid, no axes, no geometry, nothing.

## Investigation procedure

### 1. Check if shaders are loading correctly

Look for initialization logs in `Renderer::initialize()`:

```cpp
LOG_INFO("Renderer initialised — phong shader valid={}, edge shader valid={}",
         m_phong.isValid(), m_edge.isValid());
```

If `isValid()` returns false, the shader failed to compile. Common causes:
- Resource paths (e.g., `:/shaders/phong.vert`) not compiled into binary
- `.qrc` file not included in CMake build
- GLSL syntax errors or missing extensions for the target OpenGL version

### 2. Verify resources.qrc is compiled into the binary

Check CMakeLists.txt for:

```cmake
qt6_add_resources(ELCAD_RESOURCES src/resources.qrc)
# and ensure ELCAD_RESOURCES appears in your target's SOURCES or LINK_LIBRARIES
```

Verify the `.qrc` paths match what code expects:

```xml
<qresource prefix="/">
    <file>shaders/phong.vert</file>
    <file>shaders/phong.frag</file>
    <!-- etc. -->
</qresource>
```

Code should reference `:/shaders/phong.vert` (matching the `<qresource prefix>` + file path).

### 3. Check uniform name consistency between shaders and C++ code

Every uniform declared in a `.vert` or `.frag` file MUST have an exact matching name in the corresponding C++ `setVec3()`, `setMat4()`, etc. calls. Verify:

```
Shader declaration          ↔  C++ set call
─────────────────────────────────────────────
uModel                      ↔  setMat4("uModel", ...)
uView                       ↔  setMat4("uView", ...)
uProjection                 ↔  setMat4("uProjection", ...)
uNormalMatrix               ↔  setMat3("uNormalMatrix", ...)
uLightDir                   ↔  setVec3("uLightDir", ...)
uObjectColor                ↔  setVec3("uObjectColor", ...)
... (verify ALL uniforms)
```

A mismatched uniform name causes silent shader failure — the program compiles but no output is produced.

### 4. Check document state and visibility flags

The viewport renders nothing if:
- **Document is empty** (`!doc` or `doc->bodies().empty()`): Renderer returns early after grid+origin draw, so NO bodies are rendered.
- **Grid is hidden**: `m_gridVisible = false` by default — user must enable it via View menu or shortcut (e.g., Key_G).
- **Bodies are invisible**: `body->visible() == false` skips rendering for that body.

### 5. Check camera position vs. object scale

If objects exist but aren't visible:
- Camera `fitAll()` may place the camera too far from small objects (e.g., radius=500 for a 15mm origin marker).
- Origin markers, axes, or other reference geometry may be present but imperceptible at large camera distances.

### 6. Check clear color and depth buffer state

```cpp
glClearColor(0.2f, 0.2f, 0.2f, 1.0f); // dark gray — if nothing draws, this is all you see
glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
```

If depth testing is enabled but objects are behind the near plane or outside the view frustum, they'll be culled.

## Common root causes (ranked by likelihood)

1. **Empty document + hidden grid** — most common UX issue. User expects to see something but the scene is genuinely empty. Fix: enable grid by default or show axes/origin marker prominently.
2. **Shader loading failure** — `.qrc` not compiled or resource paths wrong. Check `isValid()` logs.
3. **Uniform name mismatch** — silent shader failure, no GL error in many cases. Verify every uniform.
4. **Camera too far from objects** — valid geometry renders but is invisible at the current camera distance.
5. **RHI backend mismatch** — GLES2 vs desktop OpenGL conflict (separate skill covers this).

## Quick diagnostic commands

```bash
# Run with logging to see shader validity
./elcad 2>&1 | grep -i "valid\|shader\|error"

# Verify .qrc is in the build output
nm -D ./elcad | grep -i qrc

# Check if resources embedded in binary
strings ./elcad | grep "shaders/phong.vert"
```

## When to apply

Any Qt6 project using `QOpenGLWidget`, `QRhi`, or raw OpenGL where the viewport appears empty despite no crash. Use this procedure as a systematic checklist, working from most likely to least likely causes.
