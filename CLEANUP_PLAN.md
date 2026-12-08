# Cleanup Plan

Date: 2026-12-09
Companion to `PROJECT_AUDIT.md`.

## Objective

Make the repository build reproducibly from a clean checkout, remove dead and
misleading code, keep all hardware behaviour intact, and provide documentation
that matches the implementation. No change should alter GPIO assignments,
sensor configuration, motor timing, battery thresholds or the NVS record layout
without an explicit note.

## Safety rules applied

1. Git status was checked before any edit; the tree was clean.
2. No history was rewritten and no destructive Git command was used.
3. Generated build output was removed only after confirming it is produced by
   `src/esp/tools/build_all.sh`.
4. Hardware-specific constants, pin assignments and safety comments were
   preserved.
5. Changes that cannot be validated without hardware were limited to
   compile-safe logic and documented for bench verification.

## Phase 1 — Inventory and baseline

- [x] Recursively list every tracked file.
- [x] Identify language, framework, platform and build commands.
- [x] Record the committed build status and note that it was stale.
- [x] Locate generated and duplicated content.
- [x] Search for secrets and credentials.
- [x] Map module responsibilities.

## Phase 2 — Reproducible build

- [x] Add a preflight check for `arduino-cli` to `build_all.sh`.
- [x] Rebuild all targets from the current path.
- [x] Fix the `POSTURE_MIN_DOMINANT_AXIS_DEG` compile break in test 07 by moving
      the shared value to `common/config.h`.
- [x] Confirm the display-variant link failures were stale-cache artifacts.
- [x] Record the final per-target results in `TESTING.md`.

## Phase 3 — Source cleanup

- [x] Remove unused configuration macros:
      `APP_SHUTDOWN_ADVISORY_V`, `POWER_ADC_OVERSAMPLE_SHIFT`.
- [x] Remove the unused `serialPrintFixed()` helper.
- [x] Collapse the duplicate critical-battery branch.
- [x] Make the battery fault path reachable from the main loop.
- [x] Make the calibration `SENSOR_INVALID` outcome reachable.
- [x] Use the stored gyro bias before attempting a boot refresh.
- [x] Remove the write-only `_nameSpace` member.
- [x] Use `POSTURE_MIN_DOMINANT_AXIS_DEG` in the detector instead of a duplicate
      literal.
- [x] Correct the long-press release comment.
- [x] Report `PULSE_TRAIN` from `playPulses()`.
- [x] Sample the battery before the display-test command.
- [x] Remove the duplicate button `pinMode` in test 07.
- [x] Guard the test 01 blink command when no LED is fitted.
- [x] Replace the `abs(int16_t)` saturation check in test 02.
- [x] Correct the test 02 baseline statement and the main-sketch `l` comment.
- [x] Unify the product name to **Posture Sense**.
- [x] Standardize display-option letters across `pin_config.h`, test 05 and the
      firmware README.

## Phase 4 — Structure and repository hygiene

- [x] Add `.gitignore` for `.build/`, root build logs, editor/OS files.
- [x] Remove tracked `.build/` content and the stale `build_all.log`.
- [x] Keep the existing source layout; no cosmetic directory moves.
- [x] Keep test folders numbered and self-contained.

## Phase 5 — Documentation

- [x] Replace the UTF-16 placeholder root `README.md` with a UTF-8 overview.
- [x] Add `ARCHITECTURE.md` describing modules, state machine and data flow.
- [x] Add `INSTALLATION.md` with toolchain, build and upload procedures.
- [x] Add `DEVELOPMENT.md` with conventions and extension rules.
- [x] Add `TESTING.md` with the bench sequence, commands and result matrix.
- [x] Add `CHANGELOG.md`.
- [x] Add `FILE_INVENTORY.md`.
- [x] Update `src/esp/README.md` for the product name, display labels and actual
      compile results.
- [x] Remove prompt/template residue ("the prompt requires asking") from the
      firmware README.
- [x] Correct test 02's claim that its session baseline is shared.

## Phase 6 — Validation

- [x] Build every sketch and display variant.
- [x] Re-run the build after source changes.
- [x] Verify imports and relative include paths.
- [x] Check that no GPIO assignment or NVS layout changed.
- [x] Search for new dead references and broken documentation paths.
- [x] Produce `FINAL_CLEANUP_REPORT.md`.

## Deferred or not applicable

| Item | Reason |
|---|---|
| Hardware-in-the-loop validation | No ESP32, MPU6050, motor, battery or display connected to this environment. |
| Consolidating test 02–06 drivers into the production modules | Would remove the isolation the bench sequence depends on; test 07 already covers integration. |
| Adding CI | No runner or hardware emulator is configured; the compile script is CI-ready but not wired to a service. |
| Adding a license | Requires a decision by the project owner; the README states that no license is present. |
| Reformatting the whole codebase with a tool | No formatter configuration exists; a wholesale reformat would obscure functional changes. |
| Changing the NVS record layout | Would invalidate stored calibration; not needed for this cleanup. |

## Rollback

All changes are ordinary file edits in the working tree. To review them:

```bash
git diff
git status
```

Because `.build/` was tracked in the initial commit, restoring it is possible
with `git checkout -- .build` if the original artifacts are ever needed. They
are not required to build.
