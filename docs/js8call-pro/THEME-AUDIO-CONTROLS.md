# Audio control themes

The VU meter and RX/TX gain controls now receive the selected interface theme through the existing recursive theme application. They previously bypassed that traversal and painted fixed dark backgrounds.

LIGHT uses an ivory analog meter face, dark scale/readout text and silver knobs with dark pointers. DARK uses the graphite meter face and dark metallic knobs with pale pointers. Panel backgrounds and gain captions match the surrounding interface. The needle/redline/clip LED retain their red indication; RX and TX ticks retain their distinct blue/red accents.

Theme changes repaint the controls without changing gain values, calibration, needle dynamics, clip hold, control dimensions or saved panel widths. The meter stays 174 × 96 logical pixels; each gain control stays 83 × 74. The waterfall's signal palette remains independently selected.

The optimized Release build and isolated native UI smoke checks passed in LIGHT and DARK. The native test repeatedly switches themes and checks control/parent colors, retained gain values and unchanged panel/control dimensions. Both captures were visually inspected. Worst-case meter label contrast across face gradient endpoints is at least 5.43:1 in LIGHT and 5.04:1 in DARK.

Evidence is under `pro/build/theme-controls-review/`: captures, `validation.json` and `source.patch`. Backend regressions were not repeated for these paint-only changes. No saved profile, installed app, public release, audio device or real radio is modified or opened by the isolated UI checks. CW identification remains inactive. These implementation checks preceded the separately authorized BETA 1 revision `v0.21.5-beta.1.4` distribution update. The installation result is recorded in [installation.json](../installation.json).
