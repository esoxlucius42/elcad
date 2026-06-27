# Quickstart: Validate Restore Face Sketch

## Prerequisites

1. From the repository root, configure the project:
   ```bash
   cmake -B build -DCMAKE_BUILD_TYPE=Release
   ```
2. Build the application:
   ```bash
   cmake --build build --parallel $(nproc)
   ```
3. Run the existing focused regression targets:
   ```bash
   cmake --build build --target selection_regression --parallel $(nproc)
   ctest --test-dir build --output-on-failure -R selection-regression
   cmake --build build --target sketch_intersection_regression --parallel $(nproc)
   ctest --test-dir build --output-on-failure -R sketch-intersection-regression
   ```
4. Launch the desktop app:
   ```bash
   ./build/bin/elcad
   ```

## Verification Scope

This feature restores the ability to start a new sketch from a selected 3D face without breaking the existing standard-plane sketch workflow. Validation must prove that sketch entry uses the selected face when appropriate and remains predictable when no face or an invalid face selection is active.

## Validation Status

- Automated validation complete: `cmake -B build -DCMAKE_BUILD_TYPE=Release`, `cmake --build build --parallel $(nproc)`, `cmake --build build --target selection_regression --parallel $(nproc)`, `ctest --test-dir build --output-on-failure -R selection-regression`, `cmake --build build --target sketch_intersection_regression --parallel $(nproc)`, and `ctest --test-dir build --output-on-failure -R sketch-intersection-regression` all passed for the current implementation.
- Manual validation pending: capture screenshots or a recording for Scenarios A-C before closing the feature.

## Manual Validation Scenario A: Start a sketch from a selected face

1. Open a model with at least one selectable planar face.
2. Select a face on the body.
3. Start sketch creation from the existing sketch-entry control.
4. Confirm sketch mode opens on the selected face.
5. Draw simple sketch geometry to confirm the sketch plane is usable.

**Expected result**:
- The new sketch opens on the selected face.
- The sketch plane orientation matches the face.
- Drawing begins immediately without additional setup.

## Manual Validation Scenario B: Preserve standard plane entry

1. Clear the selection.
2. Start sketch creation from each standard plane control that should remain available.
3. Confirm the created sketch opens on the requested standard plane.

**Expected result**:
- Standard plane sketch entry behaves the same as before.
- No face-based behavior is triggered when no face is selected.

## Manual Validation Scenario C: Reject ambiguous or invalid face entry

1. Create an invalid or ambiguous sketch-entry condition, such as a mixed selection or a selection that should not resolve to one face target.
2. Start sketch creation.

**Expected result**:
- The system does not silently create a sketch on the wrong plane.
- The user receives clear behavior for the invalid case, such as a visible warning or explicit fallback behavior consistent with the final implementation.

## Evidence To Capture

- Successful output from `cmake -B build -DCMAKE_BUILD_TYPE=Release`
- Successful output from `cmake --build build --parallel $(nproc)`
- Successful output from `cmake --build build --target selection_regression --parallel $(nproc)`
- Successful output from `ctest --test-dir build --output-on-failure -R selection-regression`
- Successful output from `cmake --build build --target sketch_intersection_regression --parallel $(nproc)`
- Successful output from `ctest --test-dir build --output-on-failure -R sketch-intersection-regression`
- Screenshot or recording showing sketch entry from a selected face
- Screenshot or recording showing standard-plane sketch entry still working
- Screenshot or recording showing the invalid or ambiguous face-selection case is handled predictably
