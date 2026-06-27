---
name: qt-crash-proof-selection-operations
description: Wrap Qt widget selection and UI operations with try/catch + QMessageBox to ensure the app never crashes but shows an error dialog instead
source: auto-skill
extracted_at: '2026-06-27T09:53:44.980Z'
---

# Crash-proof Qt selection/interaction operations with try/catch + QMessageBox

## Goal

Ensure the application never crashes from unhandled exceptions during user interactions (selection, box select, etc.) — instead, log the error and show a QMessageBox to the user.

## The Problem Pattern

In Qt C++ applications that work with 3D geometry (OpenCASCADE, OpenGL pick data, mesh buffers), selection operations can throw for many reasons:
- Out-of-bounds array access from invalid indices (signed-to-unsigned wrap)
- Null pointer dereference in body/face lookup
- Container corruption or iterator invalidation
- OCCT topology traversal failures

Without protection, these manifest as hard crashes with no user feedback.

## Procedure

### 1. Identify all user-triggered operations that can throw

In a Qt widget (e.g., `ViewportWidget`), find methods called from event handlers:
```cpp
// These are the entry points to wrap:
void handlePickClick(QPoint pos, bool addToSelection);
void handleBoxSelect(QRect rect, bool addToSelection);
void commitGizmoDrag();
```

### 2. Add #include <QMessageBox> to the .cpp file

```cpp
#include <QMessageBox>
```

### 3. Wrap each operation body in try/catch

Use this pattern consistently across all wrapped methods:

```cpp
void ViewportWidget::handlePickClick(QPoint pos, bool addToSelection)
{
    if (!m_document) return;

    try {
        // ... all existing selection logic ...
    } catch (const std::exception& e) {
        LOG_ERROR("pick click threw: {}", e.what());
        QMessageBox::critical(this, "Selection Error",
            QString("Failed to perform selection.\n%1").arg(e.what()));
        return;
    } catch (...) {
        LOG_ERROR("pick click threw unknown exception");
        QMessageBox::critical(this, "Selection Error",
            "An unexpected error occurred. Please report this bug.");
        return;
    }

    update();  // after the try/catch block
}
```

### 4. Apply to all selection entry points

Wrap these methods at minimum:
- `handlePickClick()` — single click selection
- `handleBoxSelect()` — box/drag selection
- `commitGizmoDrag()` — gizmo drag completion
- Any slot connected to user-triggered signals

### 5. Ensure bounds checking is also in place (complementary fix)

The try/catch is a **safety net**, not a replacement for proper validation. Also apply:
- Bounds checking for all unsigned indices against container.size()
- Negative index guards before casting to unsigned (see `auto-skill-signed-to-unsigned-conversion-out-of-bounds-crash`)
- Null pointer checks before dereferencing

## Error message guidelines

- **std::exception**: Show the exception's `what()` message — it often contains useful debugging info
- **Unknown exception**: Generic message encouraging bug report
- **Dialog title**: Use a consistent title like "Selection Error" or "Operation Error"
- **Avoid**: Technical jargon that confuses non-technical users

## When to apply

Any Qt C++ application where:
- Users interact with 3D geometry, mesh data, or complex selection systems
- Crashes from unhandled exceptions are unacceptable (production CAD apps, professional tools)
- You want crash reports to include the exception message in logs

## What try/catch does NOT fix

- **Logic bugs**: The operation will silently fail — you still need proper validation
- **Memory corruption**: May not be caught by standard exception handling
- **Segmentation faults**: Hardware-level crashes are not C++ exceptions
- **Performance**: Exception handling has negligible overhead when no exception is thrown, but avoid wrapping tight loops that execute every frame

## Prevention tips

1. **Combine both approaches**: Bounds checking prevents the bug; try/catch catches anything missed
2. **Log before dialog**: Always `LOG_ERROR` so you can review crashes in log files even if the user doesn't report them
3. **Don't swallow exceptions silently**: Always show something to the user — a silent failure is worse than a crash for debugging
4. **Use ASSERT in debug builds**: Catch bugs at development time, not production
