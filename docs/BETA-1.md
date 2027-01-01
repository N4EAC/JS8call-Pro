# JS8call Pro BETA 1 — 0.21.5

Current revision: **v0.21.5-beta.1.14**, optimized Release.

Waterfall tuning now follows upstream: normal vertical wheel movement steps on the 10-Hz grid, Control/Command uses 1 Hz, and mouse selection tunes at release. Context menus include mode-dependent receive-filter widths and disable/center actions. Activity filter centering no longer changes the transmit offset. Minimum filter widths match original JS8Submode calculations, including valid 50-Hz Slow imports. Missing preferences use upstream filter defaults; explicit saved preferences remain, with undersized widths expanded to the selected speed minimum. [Source references and details](js8call-pro/BETA-1.14-WATERFALL-CONTROLS.md).

All **50/50 offline regressions passed** in Release (80.62 s), Debug (83.14 s) and ASan/UBSan (248.15 s). Native GRAY/LIGHT/DARK checks exercise wheel modifiers, actual mouse release/capture, filter menu handlers, API validation, no-offset-retune behavior, metadata, saved panel preferences and compact layout. The extracted app passed compatibility/signature validation, HTTPS initialization and native UI checks with Homebrew access denied. Its executable code section matches the tested Release build. [Validation record](validation.json).

Installation preserved all five saved profile files byte for byte after orderly quit. Panel widths, geometry and lock preferences were not reset. Pro was left closed. [Installation verification](installation.json).

Modem, codec, TCI, audio, messaging policy/store, width lock and VU rendering sources are unchanged from BETA 1.13. CW ID remains inactive. No other application was modified and no physical audio device, radio connection or transmission was used. macOS arm64, minimum macOS 27.3; ad-hoc signed, not notarized. This focused review does not establish complete field or cross-platform parity.
