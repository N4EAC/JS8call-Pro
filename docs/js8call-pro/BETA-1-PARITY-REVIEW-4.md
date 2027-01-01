# BETA 1.10 parity review: station deselection

Reference: original JS8Call commit `a7ff1be0b389d287fdc56e2ea0d06962aa68127d`; Pro baseline `v0.21.5-beta.1.9`. Root upstream sources remain unchanged.

## Corrections

Upstream provides `deselectButton` in `mainwindow.ui:1523` with the tooltip “Deselect the current callsign for directed messaging.” `on_deselectButton_pressed` (`mainwindow.cpp:7161`) calls `clearCallsignSelected` (`mainwindow.cpp:8085`), which removes the selection-date cache and clears both Call Activity and Band Activity selection.

Pro now provides **UNSELECT** beside **CLEAR** under Call Activity, **Control → Deselect Station**, and **Deselect station** in the activity context menu. The prior context label “Clear selected callsign” was misleading: deselection does not remove a station. All three UI entry points and `STATION.DESELECT` share one path. It clears both selections and the selected-QSO start-time cache, updates directed controls, resumes HB if selection had paused it, and reapplies aging immediately. An unidentified selected Band Activity offset is deselectable even with no associated callsign. API reply ordering is retained.

UNSELECT and CLEAR have equal widths and heights, using the existing centered ConsoleButton renderer. Their action row sits below the heading within the existing Call Activity column; saved outer widths, split proportions, VU/gain placement and waterfall dimensions are retained. The extra action row uses a small amount of the table's vertical space.

Deselection retains raw activity maps, receive history, contacts/inbox, groups, frequency/offset, and unfinished composer text. An aged row can become hidden when its selection exemption ends; its saved data is retained. Selecting a station still uses upstream's CQ-stop/HB-pause behavior; deselection does not restart repeat CQ.

## Offline checks

The native UI smoke suite exercises the actual UNSELECT button event and menu command, clearing both selections/cache, retaining draft/activity/frequency, disabled state with no selection, equal button geometry, unidentified selected offsets, immediate aging, HB resume without CQ restart, and API deselection. Existing compact-window, panel hide/show, split restoration and theme checks remain. All 45/45 regressions passed in each of Release (78.08 s), Debug (82.38 s) and ASan/UBSan (251.19 s). Native UI checks passed in GRAY, LIGHT and DARK, respectively. Complete results are recorded in `validation.json` and the release logs.

## Further review findings

Full parity is still in progress. Read-only comparison identified a separate logbook/contact display cluster for a later fix: Pro currently chooses an oldest/base-callsign QSO snapshot, while upstream `LogBook::findCallDetails` fills each missing field from exact-callsign records in reverse insertion order; live empty grids should fall back to logged grids. Logbook edits should refresh cached display metadata. Manually added stations should display unknown receive telemetry rather than a synthetic received time/SNR. Those changes are not included in this selection-focused revision and are not reported as fixed.

The modem/message encoder, TCI transport and saved-profile format are unchanged. CW ID remains inactive. No real audio input/output, radio connection or RF transmission is part of validation. The macOS arm64 build is ad-hoc signed, not notarized; cross-platform and RF acceptance remain unverified.
