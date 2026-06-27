# Research: Restore Face Sketch

## Decision 1: Reuse the existing face-to-sketch-plane conversion seam

**Decision**: Restore face-based sketch creation by routing sketch entry through the existing `SketchPlane::fromFace()` path instead of introducing a new sketch-plane representation.

**Rationale**: The codebase already contains a face-to-plane conversion helper that derives an origin and orthonormal frame from an OCCT face. Reusing that seam keeps the feature aligned with current architecture and minimizes behavior drift between face-based and standard-plane sketch entry.

**Alternatives considered**:
- Add a separate face-sketch mode: rejected because it would duplicate existing sketch-mode behavior.
- Store a new face-specific sketch target type outside `SketchPlane`: rejected because the current sketch workflow already consumes `SketchPlane`.

## Decision 2: Restore the workflow at sketch-entry time in the UI layer

**Decision**: Restore the feature in the `MainWindow` sketch-entry flow so the standard plane buttons first honor a selected valid face, then fall back to the requested standard plane when no face-based target exists.

**Rationale**: The regression was caused by a GUI change, so the most direct restoration point is the UI entry path that decides which sketch plane to create. This keeps the feature understandable to users and preserves the existing sketch tool workflow once sketch mode begins.

**Alternatives considered**:
- Move face-based sketch creation into `Document`: rejected because `Document` owns sketch state, not UI intent resolution.
- Add a second explicit “Sketch on Face” command: rejected because the request is to restore a lost workflow, not redesign the UX.

## Decision 3: Reject ambiguous or invalid selections instead of guessing

**Decision**: When the current selection does not identify exactly one valid face target, stop sketch creation from using the face path and keep the outcome explicit rather than silently sketching on the wrong target.

**Rationale**: The specification requires predictable sketch entry behavior. Wrong-target sketch creation is more harmful than a visible warning or a deliberate fallback to the selected standard plane path when no face is selected.

**Alternatives considered**:
- Pick an arbitrary face from a mixed selection: rejected because it makes the workflow ambiguous.
- Always fall back to a standard plane even when face selection is invalid: rejected because it hides the problem and can surprise the user.

## Decision 4: Validate with existing regressions plus manual sketch-entry checks

**Decision**: Use the existing Release build and focused regression targets as automated coverage, and rely on manual validation to confirm the user-visible face-based sketch workflow.

**Rationale**: The repository already has selection and sketch regression targets that can catch integration breakage, while the restored workflow still needs direct viewport validation to prove the sketch opens on the selected face and remains usable for drawing.

**Alternatives considered**:
- Add a new external contract artifact: rejected because this is internal desktop interaction behavior.
- Depend only on manual validation: rejected because existing regression targets already provide useful integration coverage.
