# Data Model: Restore Face Sketch

## 1. Selected Face

**Purpose**: Represents the currently selected body face that may be used as the source for a new sketch.

**Fields**:
- `bodyId: quint64` — owning body
- `faceSelectionIndex: int` — selected face or seed-triangle identifier used to resolve the face
- `isValidSketchTarget: bool` — whether the selected face can be used for sketch creation

**Validation rules**:
- The selected face must belong to exactly one body.
- The selected face must resolve to a single valid sketch target.
- Mixed or ambiguous selections must not be treated as a valid face-based sketch source.

**Relationships**:
- One `Selected Face` may become one `Sketch Target`.
- `Document` owns the selection state; UI sketch-entry logic consumes it.

## 2. Sketch Target

**Purpose**: Represents the plane used to create a new sketch.

**Fields**:
- `targetType` — selected face or standard base plane
- `origin: QVector3D`
- `xAxis: QVector3D`
- `yAxis: QVector3D`
- `name: QString`

**Validation rules**:
- The target must resolve to a complete 2D drawing frame.
- Face-based targets must align to the selected face.
- Standard-plane targets must remain unchanged when no face is selected.

**Relationships**:
- One `Sketch Target` is used to create one `Face-Based Sketch` or standard-plane sketch.
- `SketchPlane` is the in-memory representation of the resolved target.

## 3. Face-Based Sketch

**Purpose**: Represents a newly created sketch whose drawing plane is aligned to a selected face.

**Fields**:
- `sketchId: quint64`
- `targetSource: Selected Face`
- `active: bool`
- `readyForDrawing: bool`

**Validation rules**:
- The sketch must enter sketch mode immediately after creation.
- The sketch must support the same drawing workflow as other sketches once opened.
- The sketch must not be created on an unintended plane.

**Relationships**:
- One `Face-Based Sketch` is created from one `Sketch Target`.
- `Document` owns the active sketch; `MainWindow` initiates its creation.

## State Transitions

- `No sketch active + valid face selected -> face-based sketch target resolved -> active sketch created`
- `No face selected -> standard plane chosen -> standard sketch target resolved -> active sketch created`
- `Ambiguous or invalid face selection -> face-based target rejected -> user remains outside sketch mode or uses explicit standard-plane flow`
- `Active sketch created -> sketch mode entered -> drawing tools available immediately`
