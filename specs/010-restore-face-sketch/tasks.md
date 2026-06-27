# Tasks: Restore Face Sketch

**Input**: Design documents from `/specs/010-restore-face-sketch/`
**Prerequisites**: `plan.md`, `spec.md`, `research.md`, `data-model.md`, `quickstart.md`

**Tests**: This feature uses the existing regression targets when practical and explicit manual validation in `specs/010-restore-face-sketch/quickstart.md`.

**Organization**: Tasks are grouped by user story to enable independent implementation and testing of each story.

## Phase 1: Setup (Shared Infrastructure)

**Purpose**: Confirm the current sketch-entry seams and align the validation artifacts before code changes.

- [X] T001 Confirm the affected sketch-entry and face-plane seams in `src/ui/MainWindow.cpp`, `src/sketch/SketchPlane.h`, `src/sketch/SketchPlane.cpp`, `src/document/Document.h`, and `tests/`
- [X] T002 [P] Align the build, regression, and manual evidence checklist in `specs/010-restore-face-sketch/quickstart.md`

---

## Phase 2: Foundational (Blocking Prerequisites)

**Purpose**: Establish the shared sketch-target resolution and regression scaffolding required by all user stories.

**⚠️ CRITICAL**: No user story work can begin until this phase is complete

- [X] T003 Extend reusable sketch-entry regression helpers in `tests/sketch/SketchIntersectionFixtures.h` and `tests/sketch/SketchIntersectionFixtures.cpp`
- [X] T004 [P] Add or refine face-to-sketch target helper declarations in `src/sketch/SketchPlane.h` and `src/sketch/SketchPlane.cpp`
- [X] T005 [P] Refine active-sketch entry prerequisites and selection ownership expectations in `src/document/Document.h` and `src/ui/MainWindow.cpp`
- [X] T006 Reuse the same face-target resolution seam across sketch-entry paths in `src/ui/MainWindow.cpp` and `src/sketch/SketchPlane.cpp`

**Checkpoint**: Shared face-target resolution and regression seams are ready for story-specific work.

---

## Phase 3: User Story 1 - Start a sketch from a selected face (Priority: P1) 🎯 MVP

**Goal**: Restore the ability to start a usable 2D sketch directly from a selected 3D face.

**Independent Test**: Select a valid face on an existing body, start sketch mode, confirm the new sketch opens on that face, and draw simple geometry immediately.

### Verification for User Story 1

- [X] T007 [US1] Add focused face-based sketch-entry regression coverage in `tests/sketch/SketchIntersectionSelectionTest.cpp` and `tests/sketch/SketchIntersectionExtrudeTest.cpp`
- [X] T008 [P] [US1] Document face-based sketch-entry validation steps in `specs/010-restore-face-sketch/quickstart.md`

### Implementation for User Story 1

- [X] T009 [P] [US1] Refine face-derived sketch-plane creation in `src/sketch/SketchPlane.h` and `src/sketch/SketchPlane.cpp`
- [X] T010 [US1] Route sketch creation through the selected-face path in `src/ui/MainWindow.cpp`
- [X] T011 [US1] Ensure the created sketch enters normal drawing mode immediately from the resolved face target in `src/ui/MainWindow.cpp` and `src/document/Document.h`
- [X] T012 [US1] Keep face-based sketch creation aligned with existing selection and active-sketch behavior in `src/ui/MainWindow.cpp` and `tests/selection/AdditiveSelectionTest.cpp`

**Checkpoint**: Users can start a sketch from a selected valid face and begin drawing immediately.

---

## Phase 4: User Story 2 - Preserve clear sketch entry behavior (Priority: P2)

**Goal**: Keep standard-plane sketch entry correct and make invalid face-based entry behave predictably.

**Independent Test**: Start sketch entry with no selected face and with an invalid or ambiguous face selection, then confirm the correct standard-plane or guarded behavior occurs in each case.

### Verification for User Story 2

- [X] T013 [US2] Add regression coverage for standard-plane fallback and invalid face-selection behavior in `tests/sketch/SketchIntersectionSelectionTest.cpp` and `tests/selection/AdditiveSelectionTest.cpp`
- [X] T014 [P] [US2] Document fallback and invalid-selection evidence capture in `specs/010-restore-face-sketch/quickstart.md`

### Implementation for User Story 2

- [X] T015 [P] [US2] Preserve standard-plane sketch entry behavior when no face is selected in `src/ui/MainWindow.cpp`
- [X] T016 [US2] Prevent ambiguous or invalid selections from silently creating a sketch on the wrong target in `src/ui/MainWindow.cpp`
- [X] T017 [US2] Keep status text and sketch-entry messaging aligned with the final behavior in `src/ui/MainWindow.cpp` and `.github/copilot-instructions.md`

**Checkpoint**: Face-based sketch entry is restored without breaking or obscuring the standard-plane workflow.

---

## Phase 5: Polish & Cross-Cutting Concerns

**Purpose**: Finish validation, documentation, and final evidence capture across stories.

- [X] T018 [P] Run Release configure/build validation from `specs/010-restore-face-sketch/quickstart.md`
- [X] T019 [P] Run focused `selection_regression` and `sketch_intersection_regression` validation via `tests/CMakeLists.txt` and `specs/010-restore-face-sketch/quickstart.md`
- [ ] T020 Run manual validation scenarios A-C and capture screenshots or recordings in `specs/010-restore-face-sketch/quickstart.md`
- [X] T021 [P] Refresh final automated/manual validation notes in `specs/010-restore-face-sketch/quickstart.md`

---

## Dependencies & Execution Order

### Phase Dependencies

- **Phase 1 → Phase 2**: Setup must finish before shared sketch-target and regression infrastructure work begins.
- **Phase 2 → Phases 3-4**: Shared face-target resolution and active-sketch entry behavior block all user stories.
- **Phase 3 (US1)**: Recommended MVP and first delivery slice.
- **Phase 4 (US2)**: Starts after Phase 2 and is safest after US1 because it depends on the restored face-entry seam.
- **Phase 5**: Starts after the desired user stories are complete.

### User Story Dependencies

- **US1**: No dependency on other stories after Phase 2.
- **US2**: Depends on the restored face-based sketch entry from US1 so fallback and invalid-selection behavior can be validated around the final workflow.

### Recommended Completion Order

1. Phase 1: Setup
2. Phase 2: Foundational
3. Phase 3: US1 (MVP)
4. Phase 4: US2
5. Phase 5: Polish

### Parallel Opportunities

- `T001` and `T002` can run in parallel during setup.
- `T003`, `T004`, and `T005` can run in parallel during Phase 2 before `T006` closes the shared seam.
- In **US1**, `T007` and `T008` can run in parallel before `T009`-`T012`.
- In **US2**, `T013` and `T014` can run in parallel before `T015`-`T017`.
- `T018` and `T019` can run in parallel once implementation is complete; `T021` follows the manual evidence capture in `T020`.

---

## Parallel Example: User Story 1

```text
T007 Add focused face-based sketch-entry regression coverage in tests/sketch/SketchIntersectionSelectionTest.cpp and tests/sketch/SketchIntersectionExtrudeTest.cpp
T008 Document face-based sketch-entry validation steps in specs/010-restore-face-sketch/quickstart.md
```

## Parallel Example: User Story 2

```text
T013 Add regression coverage for standard-plane fallback and invalid face-selection behavior in tests/sketch/SketchIntersectionSelectionTest.cpp and tests/selection/AdditiveSelectionTest.cpp
T014 Document fallback and invalid-selection evidence capture in specs/010-restore-face-sketch/quickstart.md
```

---

## Implementation Strategy

### MVP First (User Story 1 Only)

1. Finish Phase 1 and Phase 2.
2. Deliver Phase 3 so users can start a sketch from a selected valid face.
3. Run the focused regressions and manual face-entry checks for US1.
4. Stop and review before fallback/invalid-selection refinement.

### Incremental Delivery

1. Complete Setup + Foundational.
2. Deliver US1 and validate face-based sketch entry.
3. Deliver US2 and validate fallback plus invalid-selection behavior.
4. Finish Polish and rerun the build/regression/manual checklist.

### Parallel Team Strategy

1. One engineer owns shared face-target resolution and sketch-plane work in `src/sketch/` and `tests/sketch/`.
2. A second engineer can own sketch-entry routing and fallback behavior in `src/ui/` and `tests/selection/`.
3. After Phase 2, merge with coordination on `src/ui/MainWindow.cpp`, `src/sketch/SketchPlane.cpp`, `tests/sketch/SketchIntersectionSelectionTest.cpp`, and `specs/010-restore-face-sketch/quickstart.md`.

---

## Notes

- All tasks use the required checklist format with task IDs, optional `[P]` markers, required `[US#]` labels for story phases, and exact file paths.
- Focused automated regression tasks are included because the specification explicitly requests automated coverage when a reliable non-visual seam exists.
- No `contracts/` tasks are included because this feature does not add an external interface.
- Do not commit autonomously; leave commit decisions to the user.
