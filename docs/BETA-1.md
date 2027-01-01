# JS8call Pro BETA 1 — 0.21.5

Current revision: **v0.21.5-beta.1.9**, optimized Release.

This revision fixes activity behavior against upstream's current HEAD, `a7ff1be0b389d287fdc56e2ea0d06962aa68127d`: selected-row aging, unread-inbox retention/pinning and flags, five-minute CQ expiry, complete call sort choices, source sort/tie rules, whole-word/callsign highlighting, low-confidence brackets and age text. New profiles use upstream's unlimited callsign-aging default; explicit saved values remain. Existing saved sort directions are preserved through a one-time format migration. [Detailed comparison](js8call-pro/BETA-1-PARITY-REVIEW-3.md).

Set the Band Activity timer in **Settings → Messaging → Band Activity auto-clear (minutes, 0 = off)**, or right-click Band Activity → **Set Band Activity auto-clear timer…**. Selected rows stay visible. The timer hides inactive rows; it does not erase logs, chat or inbox data.

**45/45 offline regressions passed in Release, Debug and ASan/UBSan**, plus three final activity checks per configuration. Native tests cover selection aging, aged unread senders, mark-read/Clear behavior and unchanged preferred panel sizes. The portable app's code matches the tested optimized build and passes strict signature, identity, architecture and minimum-macOS checks. [Validation](validation.json), [logs](js8call-pro/beta1-activity-review/).

The local installation preserved all five saved profile files byte-for-byte and left Pro closed. Settings, panel widths and inactive CW ID were retained. No other app, physical audio device or radio was used/modified, and no RF transmission occurred. The modem and TCI source are unchanged. [Installation](installation.json).

Previous weather replies, Help references, themes, profiles, reporting and update controls remain. This is macOS arm64, minimum macOS 27.3, ad-hoc signed without Developer ID/notarization. Full application/platform/field parity is not established; native wxWidgets/MULTI display choices and bounded history remain adaptations.
