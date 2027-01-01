# BETA 1.14 — waterfall tuning and receive-filter parity

Reference: original JS8Call commit `a7ff1be0b389d287fdc56e2ea0d06962aa68127d`; Pro baseline `v0.21.5-beta.1.13`. Original files were read only. This review follows `plotter.cpp:786–825`, `widegraph.cpp:138–176,222–225,628–654`, and `mainwindow.cpp:961–969,1214–1218,setupJS8`.

## Confirmed controls corrected

- Waterfall wheel tuning was missing. A normal vertical wheel event now snaps the current offset down to the 10-Hz grid and moves one 10-Hz step in the event direction, matching CPlotter. For example 1735 Hz moves down to 1720 Hz, not 1730 Hz. Fine Control/Command events move 1 Hz without grid snapping. Event magnitude does not multiply the step; horizontal or zero motion is ignored. Pro retains its existing 0–5000 Hz offset bounds.
- wxWidgets on macOS uses logical Control for Command and exposes the physical Control key separately. Both explicitly use fine tuning. The waterfall tooltip and keyboard help describe the gestures; F11/F12 focused nudges remain.
- Clicking formerly retuned on mouse-down. Press now gives focus/capture, movement updates the hovered audio-frequency tooltip, and release selects the release position. Capture loss cancels selection. Double-clicks follow the same release behavior; they do not initiate transmission or a new decode action.
- The waterfall context menu now includes Disable Filter when active, Set Filter Center, and the upstream quick-width list filtered by the selected submode's minimum. Picking a width enables the receive filter. Existing history/palette/display and sync extensions remain.
- Activity-menu filter centering formerly changed the transmit audio offset. It now changes only the receive filter center, and is offered when the filter is enabled, as upstream does. The shared center action stops Pro's optional follow-offset mode. Waterfall center selection enables the filter without retuning the transmit offset.

All offset tuning still uses MainFrame's existing queued-TX/QSY guards. Filter operations remain receive settings and do not initiate CAT/PTT, Tune or message transmission.

## Mode-dependent filter widths

Upstream sets minimum width to the submode bandwidth plus twice its receive association threshold:

| Speed | Minimum width | First quick preset |
| --- | ---: | ---: |
| Normal | 70 Hz | 75 Hz |
| Fast | 112 Hz | 250 Hz |
| Turbo | 224 Hz | 250 Hz |
| Slow | 45 Hz | 50 Hz |

Pro's former fixed 120-Hz lower limit blocked valid narrow Slow/Normal filters and allowed an undersized Turbo filter. The model, inline width control, API validation, saved-width loading and original-settings import now support the correct limits. Changing speed widens a too-narrow filter; it does not shrink an already wider selection. The inline width field is disabled while filtering is off. API filter updates remain fully validated before applying a center/width pair, and never change the transmit offset.

The original width choices are 25, 50, 75, 100, 250, 500, 750, 1000, 1500 and 2000 Hz, omitting values below the active minimum. The spin control still supports intermediate widths and the existing 5000-Hz maximum. Valid imported 50-Hz Slow settings are no longer dropped as out of range.

## Defaults and preservation

When values are absent, new profiles use upstream's enabled 2000-Hz filter, independent 1500-Hz center and 50% opacity. Explicit saved enabled/disabled, center/follow, width and opacity preferences are retained. A saved width below the selected speed's minimum is clamped to that minimum when loaded, just as upstream's mode setup does. Installation itself does not rewrite the settings files. Panel widths, width lock, window geometry, VU/gain dimensions and watermark/history limits are unchanged.

## Offline validation and scope

Two new contracts compare minimum widths with compiled original JS8Submode calculations, exercise boundary/off-grid wheel reference cases, verify width validation and mode transitions, and import a real temporary original-format settings file. Native checks dispatch actual mouse press/move/release and Control/Command wheel events, check hover frequency and capture release, invoke the real menu width/center/disable handlers, verify transmit-offset independence and mode-sensitive controls, and retain all metadata and compact-layout checks.

Complete Release/Debug/ASan/UBSan regression results, LIGHT/DARK/GRAY native results and final extracted-bundle checks accompany the release. The native HTTP/TLS repair and token-free issue reporting remain. No physical audio device, radio connection, transmission or other application is used for validation. CW ID stays inactive. This is a focused active-control review, not a claim of complete platform/field parity. The timing sync formulas were also checked against WideGraph; no change was needed. macOS arm64, minimum macOS 27.3; ad-hoc signed, not notarized.
