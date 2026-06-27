# Performance Implementation Plan

## Overview

This plan covers all performance issues identified in the prior review, organized by priority (P0–P3). Each entry includes description, impact estimate, affected files, specific code changes, and step-by-step implementation instructions.

---

## P0 — Compiler Optimization Flags

### Impact: High
**Estimated speedup:** 15–30% overall. This is a free win that affects all other optimizations multiplicatively.

### Affected Files
- `CMakeLists.txt`

### Changes

Add compiler optimization flags and link-time optimization (LTO):

```cmake
# Enable optimizations
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG")
set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "-O2 -g -DNDEBUG")

# Link-time optimization (requires CMake 3.9+)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)

# Enable SIMD where available
include(CheckCXXCompilerFlag)
check_cxx_compiler_flag("-march=native" COMPILER_SUPPORTS_MARCH_NATIVE)
if(COMPILER_SUPPORTS_MARCH_NATIVE)
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -march=native")
endif()
```

### Steps
1. Open `CMakeLists.txt`
2. Add `-O3 -DNDEBUG` to release flags (or keep `-O2` for faster compile / more stable code)
3. Enable LTO with `set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)`
4. Add architecture-specific flag via `check_cxx_compiler_flag`

---

## P0 — Shader Uniform Location Caching

### Impact: High
**Estimated speedup:** 5–15% in draw-heavy scenes. `glGetUniformLocation` is a synchronous GL call that can stall the pipeline. Currently called once per frame per object for every uniform.

### Affected Files
- `src/viewport/ShaderProgram.h`
- `src/viewport/ShaderProgram.cpp`

### Changes

Add a cached uniform location map to `ShaderProgram`:

```cpp
// In ShaderProgram.h — add to private members:
#include <unordered_map>
#include <string>

std::unordered_map<std::string, GLint> m_uniformLocations;

// Add method:
GLint getCachedUniformLocation(const std::string& name);
void cacheUniformLocation(const std::string& name, GLint location);
```

In `ShaderProgram.cpp`, modify the `load()` method to pre-populate the map after linking:

```cpp
// After glLinkProgram in load():
// Cache common uniform locations
const char* uniforms[] = {
    "uModel", "uView", "uProjection", "uNormalMatrix",
    "uObjectColor", "uCamPos", "uAlpha",
    "uLightDir", "uLightColor", "uSkyColor", "ugroundColor",
    "uFillDir", "uFillColor"
};
for (const char* name : uniforms) {
    GLint loc = glGetUniformLocation(m_program, name);
    if (loc != -1) {
        m_uniformLocations[name] = loc;
    }
}
```

Replace all `glGetUniformLocation(program, "name")` calls with `getCachedUniformLocation("name")`.

### Steps
1. Add `#include <unordered_map>` and `std::unordered_map<std::string, GLint> m_uniformLocations;` to `ShaderProgram.h`
2. Add `GLint getCachedUniformLocation(const std::string& name)` declaration
3. In `ShaderProgram.cpp::load()`, after `glLinkProgram`, iterate the uniform names list and populate `m_uniformLocations`
4. Replace all `glGetUniformLocation(...)` calls with `getCachedUniformLocation(...)`
5. Add a `cacheUniformLocation()` helper for dynamic uniforms added later

---

## P1 — Eliminate Per-Frame Allocation in drawBody (Highlights)

### Impact: High
**Estimated speedup:** 5–10% frame time reduction, eliminates GC pressure from temporary vectors every frame. Currently `drawBody` creates `triCentroids`, `vertPoints`, `edgeLines`, `fillVerts` vectors each call plus calls `glBufferData(GL_DYNAMIC_DRAW)` for each highlight type.

### Affected Files
- `src/viewport/Renderer.h`
- `src/viewport/Renderer.cpp`

### Changes

Add pre-allocated member buffers in `Renderer.h`:

```cpp
// Replace the existing highlight VBO comments with:
std::vector<QVector3D> m_highlightCentroids;   // ring buffer for tri centroids
std::vector<QVector3D> m_highlightVerts;       // ring buffer for vertex points
std::vector<QVector3D> m_highlightEdges;       // ring buffer for edge lines
std::vector<QVector3D> m_highlightFillVerts;   // ring buffer for face fill

// Ring buffer indices
size_t m_hlCentroidHead{0}, m_hlCentroidTail{0};
size_t m_hlVertHead{0},     m_hlVertTail{0};
size_t m_hlEdgeHead{0},     m_hlEdgeTail{0};
size_t m_hlFillHead{0},     m_hlFillTail{0};

// Pre-allocated capacity
static constexpr size_t kHighlightCapacity = 4096;
```

In `drawBody`, replace temporary vector creation with ring-buffer pattern:

```cpp
// Instead of: std::vector<QVector3D> triCentroids; ... glBufferData(...)
// Use:
reserveHighlightBuffer(m_highlightCentroids, m_hlCentroidHead, m_hlCentroidTail, count);
// fill data into the active region
glBufferData(GL_DYNAMIC_DRAW,
             static_cast<GLsizeiptr>((m_hlCentroidTail - m_hlCentroidHead) * sizeof(QVector3D)),
             m_highlightCentroids.data() + m_hlCentroidHead,
             GL_DYNAMIC_DRAW);
```

Add a helper:

```cpp
void reserveHighlightBuffer(std::vector<QVector3D>& buf,
                            size_t& head, size_t& tail, size_t needed)
{
    // If the current buffer region is full, reset ring to beginning
    if (buf.size() - tail + head < needed) {
        head = 0;
        tail = 0;
    }
    if (buf.capacity() < kHighlightCapacity) {
        buf.reserve(kHighlightCapacity);
    }
}
```

### Steps
1. Add member buffers and ring-buffer indices to `Renderer.h`
2. In `drawBody`, replace each `std::vector<T> temp; ... push_back; glBufferData(temp.data())` with:
   a. Call `reserveHighlightBuffer()` for the appropriate buffer
   b. Write data into `buf.data() + tail` and advance `tail`
   c. Upload with `glBufferData(buf.size(), buf.data() + head, (tail - head) * sizeof(T), GL_DYNAMIC_DRAW)`
3. Reset all ring-buffer indices to 0 in `clearMeshCache()` or a new `resetHighlightBuffers()` called once per frame

---

## P1 — Matrix Inversion Caching in Camera

### Impact: Medium-High
**Estimated speedup:** 5–8% frame time reduction. Matrix inversion (`mat4::inverted()`) is expensive (O(n³) for 4×4 matrices with determinant computation). Called every frame for grid rendering and every pick call.

### Affected Files
- `src/viewport/Camera.h`

### Changes

Add cached state fields:

```cpp
// In Camera.h — add to private members:
mutable bool   m_invertedVPDirty{true};
mutable QMatrix4x4 m_cachedInvertedVP;  // (proj * view).inverted()
mutable bool   m_positionDirty{true};
mutable QVector3D m_cachedPosition;     // camera world position

// Add setter for dirty flags:
void invalidateInvertedVP() const { m_invertedVPDirty = true; }
void invalidatePosition() const { m_positionDirty = true; }
```

Modify `position()` and the inverted VP accessor:

```cpp
QVector3D Camera::position() const {
    if (m_positionDirty) {
        // Compute spherical → Cartesian once
        float x = m_radius * qSin(m_yaw) * qCos(m_pitch);
        float y = m_radius * qSin(m_pitch);
        float z = m_radius * qCos(m_yaw) * qCos(m_pitch);
        m_cachedPosition = QVector3D(x, y, z) + m_target;
        m_positionDirty = false;
    }
    return m_cachedPosition;
}

QMatrix4x4 Camera::invertedVP() const {
    if (m_invertedVPDirty) {
        m_cachedInvertedVP = (projectionMatrix() * viewMatrix()).inverted();
        m_invertedVPDirty = false;
    }
    return m_cachedInvertedVP;
}
```

Set dirty flags in the setter methods for orbit/pan/zoom:

```cpp
// In setYaw/setPitch/setRadius/setTarget setters:
m_positionDirty = true;
invalidatePosition();
invalidateInvertedVP();
```

### Steps
1. Add `m_invertedVPDirty`, `m_cachedInvertedVP`, `m_positionDirty`, `m_cachedPosition` to `Camera.h` private section
2. Modify `position()` to lazy-compute and cache
3. Create an `invertedVP()` accessor (or modify the existing one if it already does this)
4. In every setter that changes orientation/target/radius, call `invalidatePosition()` and `invalidateInvertedVP()`

---

## P1 — Matrix Inversion Caching in Grid

### Impact: Medium
**Estimated speedup:** 2–5%. Grid::render() calls `(proj * view).inverted()` every frame independently of Camera.

### Affected Files
- `src/viewport/Grid.h`
- `src/viewport/Grid.cpp`

### Changes

```cpp
// In Grid.h — add:
mutable bool   m_invVPDirty{true};
mutable QMatrix4x4 m_cachedInvVP;
void invalidateInvVP() const { m_invVPDirty = true; }
QMatrix4x4 cachedInvVP() const { return m_cachedInvVP; }

// In render():
void Grid::render(const QMatrix4x4& view, const QMatrix4x4& proj) {
    if (m_invVPDirty) {
        m_cachedInvVP = (proj * view).inverted();
        m_invVPDirty = false;
    }
    // Use m_cachedInvVP for drawing...
}
```

In `Renderer::render()`, invalidate the grid's cached VP when passing new matrices:

```cpp
// In Renderer::render(), before calling m_grid.render(view, proj):
m_grid.invalidateInvVP();  // Always invalidate since matrices change every frame
```

### Steps
1. Add `m_invVPDirty` and `m_cachedInvVP` to `Grid.h`
2. Modify `Grid::render()` to cache the inverted VP
3. Call `invalidateInvVP()` before each render call (or better: only when camera state changes)

---

## P1 — Selection Deduplication Optimization

### Impact: Medium
**Estimated speedup:** 5–15% during heavy selection (many overlapping objects). Currently uses O(n²) nested loop comparison.

### Affected Files
- `src/document/Document.cpp`

### Changes

Replace the current `dedupeSelectionItems` with a sorted-vector approach:

```cpp
// Before: O(n²) nested loop
std::vector<Document::SelectedItem> dedupeSelectionItems(const std::vector<Document::SelectedItem>& items) {
    std::vector<Document::SelectedItem> result;
    for (const auto& item : items) {
        bool found = false;
        for (const auto& existing : result) {  // ← O(n²) here
            if (item.bodyId == existing.bodyId && item.type == existing.type) {
                found = true; break;
            }
        }
        if (!found) result.push_back(item);
    }
    return result;
}

// After: O(n log n) sort + unique
std::vector<Document::SelectedItem> dedupeSelectionItems(const std::vector<Document::SelectedItem>& items) {
    if (items.size() <= 1) return items;
    
    auto sorted = items;
    std::sort(sorted.begin(), sorted.end(), [](const SelectedItem& a, const SelectedItem& b) {
        if (a.bodyId != b.bodyId) return a.bodyId < b.bodyId;
        return a.type < b.type;
    });
    
    auto last = std::unique(sorted.begin(), sorted.end(), [](const SelectedItem& a, const SelectedItem& b) {
        return a.bodyId == b.bodyId && a.type == b.type;
    });
    sorted.erase(last, sorted.end());
    return sorted;
}
```

### Steps
1. Open `src/document/Document.cpp`
2. Find the `dedupeSelectionItems` function (around line 39)
3. Replace with sort + unique approach
4. Verify `SelectedItem` has proper comparison operators or add a lambda comparator

---

## P1 — syncBodySelectionFlags Optimization

### Impact: Medium
**Estimated speedup:** 5–10% during selection operations on documents with many bodies. Currently iterates all bodies to find indices by ID (O(n) per body).

### Affected Files
- `src/document/Document.h`
- `src/document/Document.cpp`

### Changes

Add an index map in `Document.h`:

```cpp
// In Document class:
std::unordered_map<quint64, size_t> m_bodyIndexMap;  // bodyId → vector index
void rebuildBodyIndexMap();

// Call this after any body add/remove:
m_bodyIndexMap.clear();
for (size_t i = 0; i < m_bodies.size(); ++i) {
    m_bodyIndexMap[m_bodies[i]->id()] = i;
}
```

In `syncBodySelectionFlags`, replace the linear search:

```cpp
// Before: iterate all bodies to find index by ID (O(n) per body)
// After: use the map for O(1) lookup
size_t idx = m_bodyIndexMap[bodyId];  // O(1)
```

### Steps
1. Add `m_bodyIndexMap` and `rebuildBodyIndexMap()` to `Document.h`
2. Call `rebuildBodyIndexMap()` after any body is added/removed
3. In `syncBodySelectionFlags`, replace the linear search with a map lookup

---

## P2 — UndoStack Optimization

### Impact: Low-Medium
**Estimated speedup:** 5–15% for documents with many undo steps and frequent mid-stack operations. Currently uses `std::vector` with `erase(middle)` which is O(n).

### Affected Files
- `src/document/UndoStack.h`

### Changes

Replace `std::vector<UndoStep>` with `std::deque<UndoStep>` for O(1) middle erasure:

```cpp
// In UndoStack.h — change:
// std::vector<UndoStep> m_steps;
std::deque<UndoStep> m_steps;
```

Alternatively, use a two-stack (command/undo) pattern:

```cpp
// Two stacks: commands that can be undone + undone commands
std::deque<UndoStep> m_undoStack;
std::deque<UndoStep> m_redoStack;
```

### Steps
1. Open `src/document/UndoStack.h`
2. Replace `std::vector<UndoStep>` with `std::deque<UndoStep>`
3. Test that undo/redo still works correctly (deque has the same interface as vector for push_back/pop_back/front/back)

---

## P2 — BRepCheck_Analyzer Conditional Validation

### Impact: Low-Medium
**Estimated speedup:** 10–20% in TransformOps for bodies already known to be valid. `BRepCheck_Analyzer` is expensive (topological validation).

### Affected Files
- Source files containing `TransformOps` (search for "BRepCheck_Analyzer")

### Changes

Add an `isValidCached` flag to Body:

```cpp
// In Body.h — add:
bool m_isValid{true};  // cached OCCT validity state
void invalidateValidity() { m_isValid = false; }
bool isValid() const { return m_isValid; }
```

In TransformOps, skip validation if the body was already valid and no topology-changing operation occurred:

```cpp
// In the transform operation:
if (!body->isValid()) {
    BRepCheck_Analyzer analyzer(shape);
    bool ok = analyzer.IsValid();
    body->m_isValid = ok;  // cache result
}
```

### Steps
1. Find the TransformOps implementation files
2. Add `m_isValid` to Body class
3. In transform operations, add conditional validation check before calling `BRepCheck_Analyzer`

---

## P2 — Ray-AABB Intersection Deduplication

### Impact: Low
**Estimated speedup:** <5%. Code dedup only; no algorithmic improvement but improves maintainability.

### Affected Files
- `src/viewport/Renderer.cpp`

### Changes

Extract the shared ray-AABB lambda into a private utility function:

```cpp
// In Renderer.h — add as private static:
static bool rayAabbIntersects(const QVector3D& rayOrigin,
                              const QVector3D& rayDir,
                              const QVector3D& min,
                              const QVector3D& max);
```

In `Renderer.cpp`, replace both lambdas with calls to this function.

### Steps
1. Add `rayAabbIntersects` declaration to `Renderer.h`
2. Implement in `Renderer.cpp` as a static member function
3. Replace the two lambda definitions in `pickBody` and `pickHit` with calls to the new function

---

## P3 — Sketch entityById Index Map

### Impact: Low (unless sketch has 1000+ entities)
**Estimated speedup:** Significant for large sketches, negligible for small ones.

### Affected Files
- `src/sketch/Sketch.h`

### Changes

Add an index map in `Sketch`:

```cpp
// In Sketch.h — add:
mutable std::unordered_map<uint64_t, size_t> m_entityIndexMap;
mutable bool m_entityIndexDirty{true};

void rebuildEntityIndex() const {
    m_entityIndexMap.clear();
    for (size_t i = 0; i < m_entities.size(); ++i) {
        m_entityIndexMap[m_entities[i]->id] = i;
    }
    m_entityIndexDirty = false;
}

SketchEntity* entityById(uint64_t id) const {
    if (m_entityIndexDirty) rebuildEntityIndex();
    auto it = m_entityIndexMap.find(id);
    if (it != m_entityIndexMap.end()) return m_entities[it->second].get();
    return nullptr;
}
```

### Steps
1. Add `m_entityIndexMap` and `m_entityIndexDirty` to `Sketch.h`
2. Implement `rebuildEntityIndex()` and `entityById()` 
3. Invalidate on entity add/remove

---

## P3 — SnapEngine Spatial Index

### Impact: Low (unless sketches have 500+ entities)
**Estimated speedup:** Proportional to sketch size. O(n) snap search → O(log n) with spatial index.

### Affected Files
- `src/sketch/SnapEngine.h`
- `src/sketch/SnapEngine.cpp`

### Changes

Add a grid-based spatial index:

```cpp
// In SnapEngine.h — add:
struct GridCell {
    std::vector<const SketchEntity*> entities;
};
std::unordered_map<uint32_t, GridCell> m_grid;  // hash of (gridX, gridY)
float m_cellSize{10.0f};  // snap resolution in mm

void rebuildGrid() { /* populate cells from entities */ }
```

### Steps
1. Add grid data structure to `SnapEngine.h`
2. Implement `rebuildGrid()` on entity add/remove
3. Modify snap search to query only the relevant grid cell(s)

---

## Suggested Execution Order

| Phase | Tasks | Reason |
|-------|-------|--------|
| **1** | P0: Compiler flags | Free win, no code changes needed beyond CMake |
| **2** | P0: Shader uniform caching | High impact, low risk, foundation for other work |
| **3** | P1: Camera matrix caching | Reduces per-frame work across Renderer, Grid, and all rendering |
| **4** | P1: Highlight buffer pre-allocation | Eliminates most visible per-frame allocation pressure |
| **5** | P1: Selection dedup + body index map | Improves interaction responsiveness |
| **6** | P1: Grid matrix caching | Completes all matrix caching work |
| **7** | P2: UndoStack deque | Low risk, improves undo performance for large documents |
| **8** | P2: BRepCheck conditional validation | Reduces expensive OCCT validation calls |
| **9** | P2: Ray-AABB dedup | Code cleanup, no behavioral change |
| **10** | P3: Sketch entity index + SnapEngine | Only needed if large sketches are a real concern |

### Dependencies

- **P1 Highlight buffers** depends on **P1 Camera caching** (both affect Renderer rendering path)
- **P1 Body index map** is independent but works best with selection dedup for full effect
- **P2 BRepCheck** depends on understanding which operations change topology (no hard dependency)
- **P3 Sketch optimizations** are independent and can be done in any order

---

## Verification Checklist

After implementing all changes:
- [ ] Release build compiles with `-O3` and LTO enabled (`cmake --build build --config Release`)
- [ ] Frame time measured before/after each phase (use Qt's `QElapsedTimer` or similar)
- [ ] No memory leaks (run `valgrind --leak-check=full`)
- [ ] Selection still works correctly with dedup and body index map
- [ ] Undo/redo works with deque-based UndoStack
- [ ] All highlight types render without artifacts after buffer pre-allocation
- [ ] Camera orbit/pan/zoom still produces correct view matrices (dirty flags set properly)
- [ ] Grid renders correctly with cached inverted VP
