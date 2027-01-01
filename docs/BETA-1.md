# JS8call Pro BETA 1 — 0.21.5

Current revision: **v0.21.5-beta.1.3**, optimized Release. Earlier source tags and releases remain available.

## Receive and UI corrections

- Main RX follows the addressed/selected-channel routing model: traffic to the operator's full/base callsign or at the selected RF frequency enters the conversation; activity lists retain all decodes. Already displayed lines remain visible and continue on the same line as fragments arrive.
- Channel association compares dial plus audio offset, using the existing per-submode tolerance. Another band's matching audio offset does not qualify.
- New RX characters display in order at 180 ms intervals with intact Unicode characters. TX entry is forced uppercase; TX echoes are displayed as wire frames start.
- Simultaneous JS8 decoding is enabled by default and its preference persists.
- Blank CQ text falls back to the upstream CQ template; legacy CQCQCQ text is normalized.
- The compact analog VU uses a nonlinear scale, damped red needle and clip indicator. TX meter/waterfall labels no longer include LOCAL. Existing panel dimensions and gain controls are retained.
- Received MSG inbox command metadata retains the upstream trailing-space convention.

[Receive behavior](js8call-pro/RECEIVE-VIEW.md). The [previous parity corrections](js8call-pro/BETA-1-PARITY-REVIEW.md) remain included.

## Validation and preservation

**32/32 offline regressions passed in optimized Release and Debug.** The final optimized native UI smoke test passes after the history-retention correction. The final receive-view contract also covers RF-frequency matching. Prior 31-test ASan/UBSan results are historical and were not rerun for this revision. [Validation summary](validation.json).

Tests use contained loopback mocks/emulators and recorded/generated samples. No physical audio device or radio is used. Modem/wire encoding and audio/TCI transport remain unchanged. CW identification remains inactive. Saved panel-width keys are unchanged; installation preserves the profile without launching Pro.

## Distribution limits

The download is **macOS arm64**, declared minimum **27.3**, ad-hoc signed without Developer ID signing or notarization. Physical CAT/PTT/RF audio, field endurance, other platforms and complete application parity remain unverified. Bundled dependency notices/source recipes and exact tagged Pro source accompany the app. Four JS8 speeds are provided.
