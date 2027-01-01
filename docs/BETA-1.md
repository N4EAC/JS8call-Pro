# JS8call Pro BETA 1 — 0.21.5

Current revision: **v0.21.5-beta.1.7**, optimized Release. Earlier published tags and releases remain available.

This update adds GRAY with matching VU/knobs, saved normal window geometry/position, a permanent right-side audio column, cached waterfall rendering, centered relative TX trim, separate user/radio profiles, notification WAV previews, GitHub issue reporting, updates and scheduled weather drafts. It includes the upstream raw-frame and directed-command receive-log corrections. [Features and limitations](js8call-pro/BETA-1.7.md), [receive-log comparison](js8call-pro/RECEIVE-LOG-PARITY.md).

**39/39 offline regressions passed in optimized Release, Debug and ASan/UBSan**. Final service checks additionally cover minimum-macOS update gating. Native LIGHT/DARK/GRAY checks, Debug and sanitizer UI checks passed. The first sanitizer attempt encountered emulator/timing failures during a documented 931-second host sleep; a complete rerun with temporary idle-sleep prevention and lower parallelism passed. Both attempts are retained. [Validation](validation.json), [logs](js8call-pro/beta1-features-review/).

The portable ZIP passes strict signature, app identity, arm64 architecture and minimum-macOS checks; its code section matches the tested optimized app. The local Pro-only installation preserved all five saved profile files byte-for-byte, including preferred Band/Calls widths and RX split, and left Pro closed. CW ID remains inactive. No other app, real radio or physical audio device was used or modified. [Installation record](installation.json).

Weather automation prepares drafts for review; it does not arm TX or answer on-air queries in this initial implementation. Issue submission requires a session-only GitHub token, public-report consent and a final preview. Automatic checks include prereleases; update installation requires approval and an idle transmitter, verifies the repository asset digest/bundle and relaunches Pro with CAT/RX/TX stopped. The temporary previous app is removed after successful startup; failed startup rolls back. Production self-update, public issue submission, live notification playback and physical RF are not part of offline validation.

The distribution is **macOS arm64, minimum macOS 27.3**, ad-hoc signed without Developer ID/notarization. Other platforms and full field parity remain unverified. The tested 0.21.5 TCI transport/modem, four speeds and prior BETA 1 fixes remain included. Existing logs are appended without conversion.
