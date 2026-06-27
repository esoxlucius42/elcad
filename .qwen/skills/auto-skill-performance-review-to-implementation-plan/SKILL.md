---
name: performance-review-to-implementation-plan
description: Create a structured, prioritized performance optimization implementation plan from code review findings with specific code changes per task
source: auto-skill
extracted_at: '2026-06-24T18:19:04.893Z'
---

# Performance Review to Implementation Plan

When asked to create an implementation plan from a performance review, follow this structured approach to produce actionable, prioritized tasks with specific code changes.

## Procedure

### 1. Gather Context — Read Key Source Files First

Before writing the plan, read all relevant source files to understand:
- Current data structures and algorithms in use
- Existing caching patterns (or lack thereof)
- Per-frame allocation hotspots
- Class responsibilities and dependencies
- File boundaries between modules

**Key files to check:** headers for class definitions/structs, cpp files for implementation details, build files (CMakeLists.txt) for existing optimization flags.

### 2. Identify Performance Issues by Category

Look for these common patterns:
- **Compiler/build issues:** Missing `-O3`, no LTO, no SIMD flags in CMakeLists.txt
- **Shader/GL overhead:** `glGetUniformLocation` called per-frame instead of cached, per-frame `glBufferData` allocations
- **Matrix math:** Repeated matrix inversion (`mat4::inverted()`) without dirty-flag caching
- **Per-frame allocations:** Temporary vectors created every frame in draw/render paths
- **Selection/search:** O(n²) deduplication or linear search where a map/sort+unique would work
- **Data structure choices:** `std::vector` with middle erasure (O(n)) when `std::deque` gives O(1)
- **Expensive library calls:** OCCT validation (`BRepCheck_Analyzer`) called unconditionally
- **Code duplication:** Identical lambdas/functions in different methods that should be deduplicated
- **Missing indexes:** Repeated linear lookups by ID where an `unordered_map` index would help

### 3. Prioritize by Impact × Effort

Use this priority scheme:

| Priority | Criteria |
|----------|----------|
| **P0** | High impact, low risk — compiler flags, foundational caching |
| **P1** | High impact, moderate effort — buffer pre-allocation, matrix caching, selection optimization |
| **P2** | Medium impact, moderate effort — data structure changes, conditional validation |
| **P3** | Low impact or high effort — spatial indexes, specialized optimizations for edge cases |

### 4. Structure Each Task Entry

Every task must include:
- **Impact estimate:** Quantified speedup range (e.g., "5–10% frame time reduction")
- **Affected files:** List of specific file paths
- **Specific code changes:** Actual code snippets showing before/after or the target state
- **Step-by-step implementation instructions:** Numbered list of concrete actions

### 5. Add Execution Order and Dependencies

At the end of the plan:
- Group tasks into phases with a suggested execution order
- Note task dependencies (e.g., "P1 Highlight buffers depends on P1 Camera caching")
- Include a verification checklist covering compilation, profiling, correctness testing

## Output Format

Write the plan as a markdown file at the project root: `PERFORMANCE_IMPLEMENTATION_PLAN.md`

Structure:
```markdown
# Performance Implementation Plan

## Overview
Brief summary of scope and estimated total impact.

## P0 — [Task Name]
### Impact: [High/Medium/Low]
**Estimated speedup:** X–Y%
### Affected Files
- `path/to/file.h`
- `path/to/file.cpp`
### Changes
[Code snippets showing the target state]
### Steps
1. ...
2. ...

## P1 — [Task Name]
... (same structure)

## Suggested Execution Order
| Phase | Tasks | Reason |
|-------|-------|--------|
| 1 | ... | ... |

### Dependencies
- Task A depends on Task B

## Verification Checklist
- [ ] ...
```

## Key Principles

- **Be specific with code:** Don't say "add caching" — show the exact member variables, dirty flag pattern, and accessor method.
- **Quantify impact:** Give estimated speedup ranges, even if approximate. This helps the user prioritize.
- **Note dependencies:** Some optimizations compound (e.g., matrix caching + highlight buffer pre-allocation both affect Renderer rendering path).
- **Include build changes first:** Compiler flags are free wins that multiply the effect of all other optimizations.
- **Verify before recommending:** Check that files exist and grep for relevant patterns before making claims about current code state.
