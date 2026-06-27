# Implementation Plan: Restore Face Sketch

**Branch**: `010-restore-face-sketch` | **Date**: 2026-04-27 | **Spec**: `specs/010-restore-face-sketch/spec.md`
**Input**: Feature specification from `/specs/010-restore-face-sketch/spec.md`

## Summary

Restore the lost workflow that lets users start a new 2D sketch from a selected 3D face while preserving the existing standard-plane sketch entry behavior. The design centers on sketch-entry routing in `MainWindow`, face-to-plane conversion in `SketchPlane`, and validation that invalid or ambiguous selections do not silently create a sketch on the wrong target.

## Technical Context

**Language/Version**: C++17  
**Primary Dependencies**: Qt6, OpenCASCADE 7.9, OpenGL 3.3, spdlog  
**Storage**: In-memory `Document` model for bodies, selection, and active sketch state  
**Testing**: Full Release build, existing `selection_regression` and `sketch_intersection_regression` targets, plus manual viewport validation for face-based sketch entry  
**Target Platform**: Linux desktop  
**Project Type**: Native desktop CAD application  
**Performance Goals**: Preserve immediate sketch entry and interactive drawing responsiveness when entering sketch mode from a selected face  
**Constraints**: Millimetre units; `Document` remains the owner of active sketch state; OCCT-dependent code stays behind `#ifdef ELCAD_HAVE_OCCT`; UI flow remains in `ui/`; no autonomous commits, pushes, or tags  
**Scale/Scope**: `src/ui/MainWindow.cpp`, `src/sketch/SketchPlane.*`, selection/face-resolution helpers used during sketch entry, `tests/sketch/`, `tests/selection/`, feature docs in `specs/010-restore-face-sketch/`, and `.github/copilot-instructions.md`

## Constitution Check

*GATE: Must pass before Phase 0 research. Re-check after Phase 1 design.*

### Pre-Research Gate

- **PASS — Native Linux CAD Product Integrity**: Scope is limited to restoring a core Linux desktop CAD modeling workflow: sketch creation from selected model geometry.
- **PASS — Document-Centered Architecture**: `Document` remains the source of truth for selection and active sketch state, while UI and sketch-plane conversion stay in the existing Qt/viewport seams.
- **PASS — Buildable Native Stack Discipline**: The work stays inside the current C++17/CMake/Qt6/OpenGL/OCCT stack with no new dependencies.
- **PASS — Verification Evidence Required**: The plan includes full build verification, focused regression targets, and explicit manual evidence for face-based sketch entry behavior.
- **PASS — Spec Kit Alignment & Human-Controlled Delivery**: Artifacts remain aligned with the repository custom-agent workflow and preserve the no-autonomous-commit rule.

### Post-Design Re-Check

- **PASS — Scope**: Design artifacts stay focused on restoring sketch creation from a selected face and preserving clear fallback behavior for standard planes.
- **PASS — Architecture**: The design keeps sketch creation in `MainWindow`, face-plane derivation in `SketchPlane`, and selection ownership in `Document`.
- **PASS — Native Stack**: No new runtime services, libraries, or cross-language tooling are introduced.
- **PASS — Verification**: Artifacts define concrete manual reproduction steps plus existing build and regression commands.
- **PASS — Delivery Control**: `.github/copilot-instructions.md` points at this plan and no history-changing git action is introduced.

## Project Structure

### Documentation (this feature)

```text
specs/010-restore-face-sketch/
├── plan.md
├── research.md
├── data-model.md
├── quickstart.md
├── spec.md
└── checklists/
    └── requirements.md
```

### Source Code (repository root)

```text
src/
├── document/
│   └── Document.h
├── sketch/
│   ├── SketchPlane.h
│   └── SketchPlane.cpp
└── ui/
    └── MainWindow.cpp

tests/
├── selection/
└── sketch/
```

**Structure Decision**: Keep the restoration centered on `MainWindow` sketch-entry routing and the existing `SketchPlane::fromFace()` seam, with tests added or refined in the existing sketch/selection regression targets rather than introducing a new interface or external contract.

## Complexity Tracking

No constitution violations or additional complexity exceptions are required for this plan.
