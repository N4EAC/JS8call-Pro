# BETA 1.9 parity review: activity aging, flags and sorting

Reference: original JS8Call commit `a7ff1be0b389d287fdc56e2ea0d06962aa68127d`. A read-only `git ls-remote` check confirmed this is still upstream HEAD during this review. Pro baseline is `v0.21.5-beta.1.8`. Root upstream source files were not modified.

## Band Activity auto-clear

Set **Settings → Messaging → Band Activity auto-clear (minutes, 0 = off)**. The initial value for new profiles remains upstream's two minutes. There is also a **Set Band Activity auto-clear timer…** command in the Band Activity right-click menu, including its blank area. The timer hides inactive messages; it does not delete chat history, logs or stored inbox messages. Setting zero disables aging. The currently selected band row remains visible, matching upstream; deselect it to let normal aging apply. Heartbeat hiding still applies to selected rows.

## Confirmed differences corrected

| Area | Original source evidence | Pro correction |
| --- | --- | --- |
| Selected Band Activity row | `mainwindow.cpp:9712–9720,9832–9870`: selected offset exempts aged items | Apply the same offset-based exception, including MULTI rows on that selected offset. Empty rows remain hidden. The periodic UI tick detects expiration each second instead of waiting for the former 15-second full redraw. |
| Callsign aging default | `Configuration.cpp:1853–1854`: CallsignAging default 0, ActivityAging default 2 | New profiles use unlimited callsign aging. Existing explicitly saved values are retained, including a saved 60-minute setting. No user's settings file is rewritten during installation. |
| Inbox activity | `mainwindow.cpp:9397–9446,10198–10236`; `Inbox.cpp:325–352` | Retain and pin unread senders; restore display metadata for inbox-only senders addressed to this station's full/base callsign. Display flags for recent stored group messages use the source's strict 48-hour boundary. Inbox revisions update the view without a new decode. Recovered rows do not feed the modem, AUTO, HEARING or reporting. Clear/Remove suppresses the recovered row until the inbox cache is refreshed by a subsequent change, preserving explicit clear behavior. |
| Call flags | `mainwindow.cpp:10222–10254` | Unread message flag takes priority over the ACK star, followed by the CQ telephone icon. CQ expires at five minutes; an ACK star does not expire. Group rows retain blank signal/time/grid fields. |
| Activity sorting | `mainwindow.cpp:9727–9831,10078–10207` | Source ordering and stable tie/reverse rules; Slow precedes Normal/Fast/Turbo in forward speed order. Call sorting now also offers Offset, Distance, Azimuth and Last ACK. Invalid geographic coordinates remain last for either direction. Inbox senders remain pinned above ordinary sorted calls. The source's numeric SNR transformation is retained, including its behavior for out-of-range values. |
| Sort settings | Pro's previously persisted IDs 1–3 meant newest/strongest/fastest first | Migrate the reverse bit once in memory when reading old preferences, preserving the user's chosen primary direction. Save an explicit sort-format version on the next normal settings save, preventing repeated inversion. Existing sort IDs and splitter preferences are retained; source tie ordering is intentionally corrected. |
| Highlighting | `mainwindow.cpp:8134–8148,9980–10014` | Match parsed full/base callsigns and whole words, rather than substrings. Primary words override secondary words, then CQ, then own-call highlighting. RED no longer matches REDWOOD, and N0CALL no longer falsely matches N0CALLX. Existing theme colors and contrast rules remain. |
| Display representation | `mainwindow.cpp:121–131,9888–9921` | Age text uses now, rounded 15-second intervals, minutes, hours and days. Low-confidence band messages use brackets; complete-message EOT placement follows the source. Pro's explicit missing-frame indicator remains. |

The call-activity API retains upstream's strict aging filter: selected or unread exceptions in the visible table do not make an expired station appear in RX.GET_CALL_ACTIVITY. RX.GET_BAND_ACTIVITY retains cached band frames independently of the display timer.

## Verification and scope

New offline contracts cover exact aging/CQ/group-message boundaries, selection exceptions, full/base inbox ownership, recovered telemetry, all sort modes and reverse/tie cases, invalid grids, saved-sort migration, highlighting precedence and confidence/EOT formatting. Aging is compared against the original Qt whole-second expression. Native UI tests exercise selection aging, an aged unread sender, mark-read removal, explicit Clear, and unchanged preferred panel sizes. Prior weather, logging, codec, API, modem, audio/CAT/PTT mock and recovery regressions remain in the suite.

This review changes display policy and settings discoverability, not the over-the-air protocol. The JS8 encoder/decoder and TCI transport are unchanged; CW ID remains inactive. No physical radio, audio device, RF transmission or other application is used or modified. Full cross-platform/field parity is not established. Native wxWidgets rendering, Pro's assembled/MULTI row model and bounded display history remain adaptations rather than a claim of a pixel-identical Qt client.
