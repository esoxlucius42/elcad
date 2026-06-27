# Feature Specification: Restore Face Sketch

**Feature Branch**: `010-restore-face-sketch`  
**Created**: 2026-04-27  
**Status**: Draft  
**Input**: User description: "when user selects a face of the 3d object he should be able to create 2d sketch on it. this function existed before but got lost in gui change"

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Start a sketch from a selected face (Priority: P1)

As a CAD user, I want to start a 2D sketch directly from a selected object face so I can continue modeling from existing geometry without manually recreating the sketch plane.

**Why this priority**: This restores a lost core workflow. Without it, users must leave the 3D context and use slower workarounds to sketch on model geometry.

**Independent Test**: Can be fully tested by selecting a valid face on an existing body, starting sketch mode, and confirming the new sketch opens on that face and is ready for drawing.

**Acceptance Scenarios**:

1. **Given** a user has selected a valid body face, **When** they start sketch creation, **Then** the system creates a new sketch aligned to that selected face.
2. **Given** a new sketch was started from a selected face, **When** sketch mode opens, **Then** the user can immediately draw 2D geometry on that face-aligned sketch plane.

---

### User Story 2 - Preserve clear sketch entry behavior (Priority: P2)

As a CAD user, I want sketch entry to behave predictably when no valid face is selected so I can understand whether I am sketching on a model face or on one of the standard base planes.

**Why this priority**: Restoring face-based sketching should not make sketch entry confusing or ambiguous. Users need clear, dependable behavior in both face-based and standard plane workflows.

**Independent Test**: Can be fully tested by comparing sketch entry with and without a selected face and confirming the correct sketch target is used in each case.

**Acceptance Scenarios**:

1. **Given** no face is selected, **When** the user starts sketch creation from a standard plane control, **Then** the system opens a sketch on the requested standard plane.
2. **Given** an invalid or ambiguous face selection exists, **When** the user starts sketch creation, **Then** the system does not silently create a sketch on the wrong target and instead keeps the workflow understandable to the user.

### Edge Cases

- What happens when the selected face cannot support a usable 2D sketching workflow?
- How does the system behave when multiple faces or mixed selections are active at sketch start time?
- What happens if the user changes selection or cancels immediately after entering sketch mode from a selected face?

## Verification & Evidence *(mandatory)*

### Required Evidence

- **Automated Coverage**: Add or update focused regression coverage when there is a reliable non-visual seam for face-based sketch entry; otherwise document why manual evidence is the primary validation.
- **Manual Validation**: 1. Open a body with a selectable face. 2. Select a face. 3. Start sketch creation. 4. Confirm the sketch opens on the selected face. 5. Draw simple sketch geometry to confirm the plane is usable. 6. Repeat without a face selected and confirm standard plane sketch entry still works as expected.
- **Artifacts / Measurements**: Successful build output, any focused regression results, and screenshots or recordings showing sketch entry from a selected face and from a standard plane.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: System MUST allow users to create a new 2D sketch from a selected 3D object face when that face is a valid sketch target.
- **FR-002**: System MUST align the created sketch to the selected face so drawing occurs on that face-based sketch plane.
- **FR-003**: System MUST preserve existing standard-plane sketch creation when no face-based sketch target is selected.
- **FR-004**: System MUST prevent sketch creation from silently using the wrong target when the current selection is invalid or ambiguous for face-based sketching.
- **FR-005**: System MUST make the face-based sketch available immediately in sketch mode so the user can begin drawing without extra setup.

### Key Entities *(include if feature involves data)*

- **Selected Face**: A user-chosen face on an existing 3D body that may serve as the source for a new sketch.
- **Sketch Target**: The destination plane used to create a new sketch, either a selected face or a standard base plane.
- **Face-Based Sketch**: A newly created 2D sketch whose drawing plane is aligned to a selected body face.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: In reviewer validation, users can start a sketch from a selected valid face in every exercised reproduction case without needing a workaround.
- **SC-002**: In reviewer validation, the created sketch is aligned to the selected face in 100% of exercised face-based sketch starts.
- **SC-003**: Users can begin drawing on the new face-based sketch immediately after entering sketch mode in the primary workflow.
- **SC-004**: Standard plane sketch creation remains correct in all exercised validation cases when no face is selected.

## Assumptions

- Face-based sketch creation applies to faces that can reasonably host a 2D sketch workflow.
- Restoring sketch creation from a selected face is in scope; redesigning the broader sketch UI is not.
- Existing sketch tools, drawing behavior, and standard plane entry controls remain the baseline workflow outside this restoration.
