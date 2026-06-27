---
name: auto-skill-dirty-flag-caching-in-hot-paths
description: Implement dirty-flag-based lazy caching to eliminate expensive per-frame recomputation in rendering hot paths (e.g., matrix inversion, spherical→Cartesian conversion)
source: auto-skill
extracted_at: '2026-06-24T18:39:05.012Z'
---

## Dirty-Flag Caching for Rendering Hot Paths

When a rendering or simulation hot path repeatedly computes an expensive value (e.g., `QMatrix4x4::inverted()`, coordinate transforms, BVH rebuilds), use a mutable dirty-flag pattern to cache the result and only recompute when the underlying state actually changes.

### Procedure

1. **Identify the expensive operation** — find calls that are O(n³) or otherwise costly, invoked every frame in render/update loops.

2. **Add mutable cached state + dirty flag to the owning class:**
   ```cpp
   mutable bool   m_xxxDirty{true};
   mutable ReturnType m_cachedXxx;
   ```

3. **Create a const accessor that lazy-computes:**
   ```cpp
   ReturnType xxx() const {
       if (m_xxxDirty) {
           m_cachedXxx = /* expensive computation */;
           m_xxxDirty = false;
       }
       return m_cachedXxx;
   }
   ```

4. **Create const invalidation helpers** (one per cache):
   ```cpp
   void invalidateXxx() const { m_xxxDirty = true; }
   ```
   These must be `const` since they're called from const methods and const member functions.

5. **Call invalidation from every mutation path** — every method that changes the underlying state must call the relevant invalidation helpers:
   - Navigation methods (orbit, pan, zoom)
   - View preset methods (setViewFront, etc.)
   - Resize methods
   - State toggle methods

6. **Add overload methods in dependent classes** to accept pre-computed values instead of computing them fresh:
   ```cpp
   // Original (unchanged for callers that don't care)
   void render(const QMatrix4x4& view, const QMatrix4x4& proj, float near_, float far_);

   // Overload that accepts pre-computed value
   void render(const QMatrix4x4& view, const QMatrix4x4& proj,
               const QMatrix4x4& invVP, float near_, float far_);
   ```

7. **Update callers** to use the overload with the cached value:
   ```cpp
   m_grid.render(view, proj, camera.invertedVP(), camera.nearPlane(), camera.farPlane());
   ```

### Common pitfalls

- **Missing declarations:** Ensure all invalidation helpers are declared in the class header (as `const` member functions), not just defined as free functions in the `.cpp`. This is the most common cause of "not declared in this scope" build errors.
- **Forgetting a mutation path:** Every method that changes underlying state must invalidate. Audit with grep for all methods that modify relevant members.
- **Const correctness:** The accessor and invalidation helpers are both `const` — the mutable flags allow state modification within const methods.

### When to use this pattern

- Matrix inversion, decomposition, or other math operations in render/update loops
- Coordinate system transforms (spherical→Cartesian, world→local)
- BVH/KD-tree rebuilds, frustum culling recomputation
- Any value that depends on a small set of inputs and is queried frequently

### When NOT to use this pattern

- The value changes every frame anyway (no benefit from caching)
- The computation is already O(1) or trivially fast
- Thread safety is required without additional synchronization (this pattern is not thread-safe by default)
