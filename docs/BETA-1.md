# JS8call Pro BETA 1 — 0.21.5

This release packages the reviewed 0.21.5 UI update. It excludes pending 0.21.6 TCI experiments. CW identification remains inactive.

## UI changes

- Reduced waterfall height gives conversation/activity more vertical room while retaining saved panel widths and split preferences.
- RX and TX gain knobs fit together beneath the analog meter. TX and Tune keep their separate saved output settings. Live level changes use a short gain ramp to avoid an abrupt amplitude step.
- Monaco defaults for RX/TX and activity text where installed. Installed monospaced choices have a live preview; chat/activity text sizes remain adjustable.
- Receive/transmit fragments appear incrementally and in first-seen order. Updates patch existing text rather than replacing the entire conversation. No bracketed transmission status is appended to the chat text.

## Validation

Before installation, 25/25 normal CTest regressions and 25/25 ASan/UBSan regressions passed. Sanitizer leak detection was disabled. Light/dark native UI smoke checks passed. Tests cover independent upstream encode/decode comparisons, recorded audio, improved dictionary/decoder contracts, message scheduling/inbox/API/reporting, import/band hopping, CAT/PTT sequencing and recovery, TCI float-buffer continuity/queue cancellation/local emulator playback, settings/shortcuts and live TX/Tune gain.

These results do not certify real radio timing, analog/RF audio quality, every server implementation, overnight operation or non-macOS platforms. TCI behavior must be checked with the user's particular server and configuration. The beta makes no claim of a universal fix for server-side audio distortion.

The local UI installation preserved the saved settings byte-for-byte, including panel preferences. Pro was not launched, no real radio was connected and no transmission occurred during that installation. Public source export excludes local profiles, diagnostic captures and unrelated applications.

## Distribution limits

The downloadable development app is arm64, declares macOS 27.3 as its minimum and is ad-hoc signed, without notarization. It is not a universal or older-macOS build. Root upstream sources are retained for the native Pro build and reference tests; the upstream Qt GUI is not the Pro UI.

The tested build configuration is Debug. A fresh optimized Release build exposed an unresolved reporting `pimpl<SpotClient::impl>` destructor at link time; it is recorded as a build limitation rather than changing transport/reporting source in this UI-only release.

The release packager removes duplicate assets from Contents/MacOS only after verifying identical copies under Resources. This avoids extended-attribute-dependent resource signatures; the extracted ZIP passed strict deep signature verification. Runtime UI/transport source is unchanged by this packaging fix.

The clean exported Debug source also passed all 25/25 tests in a separate contained offline run (278.16 seconds). See [machine-readable results](validation.json) and [CTest output](offline-regression-results.txt).
