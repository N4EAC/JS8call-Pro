# JS8call Pro BETA 1 — 0.21.5

Current revision: **v0.21.5-beta.1.12**, optimized Release.

View → **Lock Call Activity Width** is initially enabled without resetting the saved width. Unlock it to resize the right divider, then relock it to keep the new width. Window resizing and long activity text retain the preferred width within available space. The VU uses uniform, centered aspect fitting so its bezel, needle, dial text and clip LED cannot stretch. Meter height, gain controls and other panel sizing remain. [Behavior and validation scope](js8call-pro/BETA-1.12-METER-LAYOUT.md).

**5/5 focused offline contracts passed in Release, Debug and ASan/UBSan.** Native checks passed in GRAY/LIGHT/DARK, including locked/unlocked drags, window growth/restoration, long-text growth, profile persistence, legacy defaults and compact layouts. The final extracted app passed native UI, strict signature/identity/architecture/minimum-OS checks and offline TLS initialization with Homebrew reads denied. The packaged executable code matches the tested Release build. [Validation](validation.json), [logs](js8call-pro/beta1-meter-review/). The full modem/audio soak suite was not repeated for this UI-only change.

The BETA 1.11 HTTPS and token-free issue-reporting fixes remain. Modem/message/TCI/audio sources and inactive CW ID are unchanged. No real profile, installed app or other application was changed during preparation; no physical audio device, radio connection or transmission was used. Installation/publication were explicitly authorized. The local installation preserved all five saved profile files byte-for-byte after orderly quit and left Pro closed. [Installation verification](installation.json). macOS arm64, minimum macOS 27.3, ad-hoc signed; not notarized.
