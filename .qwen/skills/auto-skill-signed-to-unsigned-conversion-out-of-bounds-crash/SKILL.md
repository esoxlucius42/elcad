---
name: signed-to-unsigned-conversion-out-of-bounds-crash
description: Diagnose and fix crashes caused by casting -1 (invalid sentinel) from signed int to unsigned size_t, resulting in silent out-of-bounds array access
source: auto-skill
extracted_at: '2026-06-27T09:39:34.981Z'
---

# Diagnose: Signed-to-unsigned conversion causes out-of-bounds crash

## Symptom

Application crashes (segfault, assertion failure, or silent corruption) when interacting with 3D geometry — typically during selection highlighting, mesh traversal, or face building operations. No obvious error message; often a heap-use-after-free or buffer overflow in sanitizers.

## The Bug Pattern

When C++ code stores -1 as an "invalid" sentinel in a **signed** integer field (e.g., `int index = -1`), then casts it to **unsigned** for array indexing:

```cpp
// BAD — signed int, -1 is invalid sentinel
int triIndex = -1;

// Silent conversion: -1 → UINT64_MAX (or UINT32_MAX)
size_t base = static_cast<size_t>(triIndex) * 3;
// base wraps to 2 due to unsigned overflow!

if (base + 2 < indices.size()) {  // May pass trivially
    auto v0 = verts[indices[base+0]];  // Out-of-bounds read!
}
```

This is especially dangerous because:
1. **No compiler warning** — `static_cast` from signed to unsigned is explicit and intentional-looking
2. **Wrap-around arithmetic** can make bounds checks pass when they shouldn't (e.g., `UINT64_MAX * 3 + 2 < N` may be true for small N)
3. **Undefined behavior** — out-of-bounds access is UB; the crash may manifest anywhere, not at the bug site

## Investigation procedure

### 1. Find all casts from signed int to unsigned size_t/size_t* where -1 is a possible value

Search patterns in code:
```bash
# Casts involving index variables that could be -1
grep -rn "static_cast<size_t>.*index" src/
grep -rn "static_cast<size_t>.*tri" src/
grep -rn "static_cast<unsigned>" src/

# Look for unsigned indexing of vectors where source is signed
grep -rn "\[.*\]" src/ | grep "pi\["   # pickIndices access patterns
```

### 2. Trace the data flow: where does the value originate?

For each suspicious cast, trace back to the source:
- Is it an **index field** in a selection struct (e.g., `SelectedItem::index`)?
- Is it from **adjacency data** that uses -1 for "no neighbor"?
- Is it a **return value** from a function that returns -1 on failure?

Check the type definition:
```cpp
// If index is int (signed), -1 is valid to represent "none"
struct SelectedItem {
    int index;  // -1 = invalid — NEVER cast directly to unsigned!
};
```

### 3. Check for wrap-around bypassing bounds checks

The critical check: does the bounds guard actually prevent the overflow?

```cpp
// DANGEROUS — wrap-around can bypass this:
size_t base = static_cast<size_t>(tri) * 3;
if (base + 2 < pi.size()) { ... }
// If tri == -1: base wraps to 2, 2+2=4, passes if pi.size() > 4

// SAFE — check the signed value first:
if (tri < 0 || static_cast<size_t>(tri) * 3 + 2 >= pi.size()) { ... }
```

### 4. Check all array/vector indexing from mesh pick data

In OpenCASCADE-based CAD apps, `MeshBuffer::pickIndices()` stores **signed int** values:
- Valid vertex indices: non-negative
- Invalid/missing edges in adjacency: **-1 sentinel**

Every use of `pi[i]` as an array index must validate it's non-negative and within bounds:
```cpp
int edgeIdx = pi[base + local];  // Could be -1!
if (edgeIdx < 0 || static_cast<size_t>(edgeIdx) >= pv.size()) continue;
auto v = pv[edgeIdx];  // Safe now
```

## Fix patterns

### Pattern 1: Early return for negative indices

At the top of any loop or function that processes selection items:
```cpp
for (const auto& s : selItems) {
    if (s.bodyId != body->id()) continue;
    if (s.index < 0) continue;  // Skip invalid selections BEFORE any handler
    // ... rest of processing
}
```

### Pattern 2: Validate before casting to unsigned

```cpp
// Before: size_t base = static_cast<size_t>(tri) * 3;
if (tri < 0 || static_cast<size_t>(tri) * 3 + 2 >= pi.size()) return {};

size_t base = static_cast<size_t>(tri) * 3;  // Now safe to cast
```

### Pattern 3: Validate adjacency neighbor indices

```cpp
for (int nb : neighbors[cur]) {
    if (nb < 0 || nb >= triCount) continue;  // Already present in some code
    if (visited[nb]) continue;
    // Safe to use nb as array index
}
```

### Pattern 4: Validate pick indices before using as vertex array indices

```cpp
unsigned int i0 = static_cast<unsigned>(pi[base+0]);
if (i0 >= pv.size()) return {};  // Guard against -1 sentinel
auto v0 = pv[i0];
```

## When to apply

Any C++ project that:
- Uses **signed integers** as array indices with **-1 as invalid sentinel**
- Casts signed values to **unsigned** for vector/array indexing
- Works with **mesh data structures** (pick indices, adjacency lists) from OpenCASCADE or similar geometry kernels
- Has selection/highlighting systems where items can be "unselected" (-1 index)

## Prevention tips

1. **Use `std::optional<int>` or explicit enum** instead of -1 sentinel:
   ```cpp
   struct SelectedItem {
       std::optional<int> index;  // nullopt = invalid — no cast ambiguity
   };
   ```

2. **Use unsigned types with explicit "invalid" constant**:
   ```cpp
   static constexpr int INVALID_INDEX = -1;
   if (idx == INVALID_INDEX) continue;
   ```

3. **Enable sanitizers in debug builds**: `-fsanitize=address,undefined` will catch out-of-bounds access immediately at the bug site rather than later as corruption.

4. **Code review checklist**: When reviewing code that casts signed to unsigned for array indexing, always trace back to verify the source cannot be -1 or negative.
