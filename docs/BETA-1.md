# JS8call Pro BETA 1 — 0.21.5

Current revision: **v0.21.5-beta.1.5**, optimized Release. Earlier source tags and releases remain available.

## Parity corrections

- Dynamic API Grid/Info/Status values remain separate from configured settings. Empty values fall back independently; disabled updates stay inactive; enabling clears stale dynamic location. Settings editing uses saved values and retains active overrides without persisting them.
- Original-settings import retains the simultaneous-decoder preference, including named configurations. Genuine INI true/false flags no longer become false through failed numeric conversion; legacy numeric/custom-enum flags remain supported.
- `<MYCQ>` applies the same trimmed legacy CQ normalization before nested macro expansion. An empty macro remains empty, while a CQ action retains its upstream default template.
- Interrupted-TX logs use the text actually started, not the unsent draft suffix. Pre-key cancellations do not write TX entries. AGN and delivery completion rules remain unchanged.

[Detailed comparison and remaining limits](js8call-pro/BETA-1-PARITY-REVIEW-2.md).

## Verification and installation

**35/35 offline regressions passed in optimized Release, Debug and ASan/UBSan**. Leak detection is disabled for system/framework allocations. The production native UI checks passed in optimized and sanitizer builds, covering API fallback/enable/clear behavior, settings editing, themes and panel preservation. Import tests include a separate-process writer using original Qt types; packed-frame and recorded-decoder parity contracts remain in the full suite. [Validation](validation.json).

The portable ZIP passes strict deep signature checks and its executable code matches the tested optimized build. The local installation preserved all five profile files, including settings and panel-width preferences, retained the prior Pro bundle and left Pro closed. No other application was modified, real radio connected or RF transmitted. [Installation record](installation.json).

## Retained behavior and limits

The previous LIGHT/DARK audio controls, live chat, receive routing, four JS8 speeds, icon and messaging/telemetry corrections remain included. Panel-sizing code, audio/TCI transport and modem/wire encoding are unchanged. CW identification remains inactive.

This remains an unofficial GPL-3.0-or-later beta with incomplete application/platform/field parity. Pro receive logs still use assembled records rather than upstream's per-frame ALL.TXT format. Physical CAT/PTT/RF audio, every server and overnight operation remain unverified. The app is macOS arm64, declared minimum 27.3, ad-hoc signed without Developer ID signing or notarization. Exact tagged source, dependency notices/source recipes and checksums accompany the download.
