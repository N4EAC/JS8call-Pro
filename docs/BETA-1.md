# JS8call Pro BETA 1 — 0.21.5

Current revision: **v0.21.5-beta.1.4**, optimized Release. Earlier source tags and releases remain available.

## Audio-control theme correction

The VU meter, RX/TX gain knobs and their panels now follow LIGHT/DARK selection. LIGHT uses an ivory meter face and silver knobs with dark labels/pointers; DARK uses graphite and dark metallic surfaces with pale labels/pointers. Needle, redline and clip warnings remain red, with distinct blue RX and red TX tick accents. Parent/panel backgrounds match the interface.

Theme changes preserve gain values, meter calibration, needle dynamics, clip hold, control dimensions and saved panel widths. The independently selected waterfall signal palette remains unchanged. [Implementation and verification](js8call-pro/THEME-AUDIO-CONTROLS.md).

## Validation

The optimized Release build and isolated native UI smoke checks passed in LIGHT and DARK. Repeated theme switching verifies retained gain values and unchanged control/panel dimensions. Both captures were visually inspected. Minimum nominal meter-label contrast is 5.43:1 in LIGHT and 5.04:1 in DARK. [LIGHT preview](images/beta1-light.png) · [DARK preview](images/beta1-dark.png).

Backend tests were not rerun for this paint-only revision. The preceding `v0.21.5-beta.1.3` passed 32/32 offline regressions in Release and Debug. Previous sanitizer results are historical. [Machine-readable validation](validation.json).

## Retained behavior and distribution

The previous receive-routing, progressive text, uppercase TX entry, CQ and messaging/telemetry parity fixes remain included. Four JS8 speeds are provided. Audio/TCI transport and modem/wire encoding are unchanged; CW identification remains inactive.

The download is **macOS arm64**, declared minimum **27.3**, ad-hoc signed without Developer ID signing or notarization. Physical CAT/PTT/RF audio, other platforms, field endurance and complete application parity remain unverified. No real radio/audio device is used for this update. Exact tagged source, checksums and bundled dependency notices/source recipes accompany the app. Installation preservation is recorded in [installation.json](installation.json).
