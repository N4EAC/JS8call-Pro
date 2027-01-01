# JS8call Pro BETA 1 — 0.21.5

Current revision: **v0.21.5-beta.1.15**, optimized Release.

Activity tables now match upstream signed two-digit SNR reports with dB units and blank out-of-range sentinel values. Drift uses integer milliseconds instead of tenths of a second. ACK/CQ flag tooltips explain station state with the original priorities and expiry, age tooltips expose receive timestamps in UTC, and Band Activity message tooltips expose clipped full text. Raw telemetry/API values and sorting are unchanged. [Comparison and details](js8call-pro/BETA-1.15-ACTIVITY-TELEMETRY.md).

All **51/51 offline regressions passed** in Release (78.91 s), Debug (79.68 s) and ASan/UBSan (249.08 s). The new telemetry contract covers SNR padding/ranges/sentinels, millisecond truncation, invalid numeric input, UTC timestamps and flag tooltip priorities/expiry. Native GRAY/LIGHT/DARK checks verify both actual rendered tables and tooltips while retaining metadata, waterfall/filter and compact-layout checks. The extracted app passed compatibility/signature validation, HTTPS initialization and native UI checks with Homebrew access denied. Its executable code section matches the tested Release build. [Validation record](validation.json).

Installation preserved all five saved profile files byte for byte after orderly quit. Panel widths, geometry and lock preferences were not reset. Pro was left closed. [Installation verification](installation.json).

Modem, codec, TCI, audio, messaging policy/store, waterfall, width lock and VU rendering sources are unchanged from BETA 1.14. CW ID remains inactive. No other application was modified and no physical audio device, radio connection or transmission was used. macOS arm64, minimum macOS 27.3; ad-hoc signed, not notarized. This focused review does not establish complete field or cross-platform parity.
