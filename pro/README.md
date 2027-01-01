# JS8call Pro 0.21.5 — BETA 1

The wxWidgets client is built from this directory. See the [project overview](../README.md), [build instructions](../docs/BUILDING.md) and [BETA 1 notes](../docs/BETA-1.md).

Revision `v0.21.5-beta.1.4` makes the analog VU meter, RX/TX gain knobs and their panels follow LIGHT/DARK theme selection. Theme changes repaint the controls without altering gain values, calibration, clip hold, needle dynamics, control dimensions or saved panel widths. [Theme review](../docs/js8call-pro/THEME-AUDIO-CONTROLS.md).

The optimized Release build and isolated native UI smoke checks pass in LIGHT and DARK, including repeated theme switching, preserved gain values and unchanged dimensions. Backend tests were not rerun for these paint-only changes; the preceding revision passed all 32 offline regressions in Release and Debug. Its prior sanitizer evidence remains historical. Audio/TCI transport, modem/wire encoding and CW-ID behavior are unchanged; CW ID remains off. The receive-routing and other BETA 1 parity corrections remain included.
