# BETA 1.13 — logbook metadata and manual-station parity

Reference: original JS8Call commit `a7ff1be0b389d287fdc56e2ea0d06962aa68127d`; Pro baseline `v0.21.5-beta.1.12`. Original source files remain unchanged.

## Logbook lookup

`logbook/adif.cpp:272–286,311–314` inserts exact full-callsign keys into QMultiHash and returns that key's records in reverse insertion order. `logbook/logbook.cpp:78–104` fills grid, date, name and comment independently from the first nonempty field in that order. QSO date order and base-callsign merging are not used. Pro now follows those rules instead of choosing its oldest base-callsign record. Portable calls such as K1ABC/P and K1ABC/M keep distinct worked markers and details. Last Logged uses QSO start date in UTC, as in upstream `MainWindow::acceptQSO`.

The activity table shows the first four locator characters and a full-locator tooltip, with live decoded grids taking precedence over the logbook fallback. The resolved full locator drives distance/bearing sorting and display, RX.GET_CALL_ACTIVITY grid data, and the selected QSO's grid default. The worked marker has a Last Logged tooltip; name/comment tooltips show their full text. Logbook names are not silently inserted into a new QSO's Name field.

Pro's explicit Name/comment contact overrides are retained, including intentionally empty values. When no override exists, the editor starts with the visible logbook name/comment. These overrides are a Pro extension rather than a new upstream data rule.

## Refresh after changes

A runtime metadata revision invalidates the UI cache after committed QSO insert/edit/import/clear and contact upsert/erase. Empty duplicate imports and rolled-back writes do not advance it. The revision is advanced before log export, so a committed database edit remains visible even if exporting ADIF/text logs fails. Inbox/saved-message/state/receive-log changes do not reload the logbook. The timer refreshes activity after edits, including during a modal logbook session, and closing the logbook explicitly refreshes it.

Historical grid fallback is a display/API/log-dialog projection. It does not overwrite raw receive observations or feed an old logged grid into the modem/AUTO/reporting path. Real decodes replace manual placeholders and keep live grids preferred; editing/clearing history can update fallback values without erasing received locations. No LOG.QSO/reporting event is generated merely by refreshing metadata, and editing an old record retains its ID.

## Manually added stations: corrected earlier review detail

Upstream Add Station (`mainwindow.cpp:1040–1067`) value-initializes CallDetail and sets only the callsign. It does not assign the local dial, selected offset/speed, or a received timestamp. Pro now does the same: UTC/dial/offset/SNR/drift remain zero, with Normal as the zero submode, and no CQ/ACK/received-message data is fabricated. Re-adding an existing callsign resets that call entry to the same manual defaults, matching upstream.

Earlier review notes inferred blank telemetry from the `ONLY_SHOW_HEARD_CALLSIGNS` branch at `mainwindow.cpp:10265`. That macro is not enabled in the default source configuration; the active branch displays the zero placeholders. Qt's invalid QDateTime has secsTo(now) = 0, so upstream's `since()` displays **now**, and a manual entry does not expire just because callsign aging is enabled. Pro matches that default behavior: zero signal placeholders, Normal, now, and UTC zero in the API. A tooltip explicitly explains that there is no received timestamp and zero signal fields are placeholders, not measurements. Logbook details can still appear for an exact manually entered callsign. Sessions retain the unset timestamp across restart.

Previously saved Pro entries with fabricated timestamps cannot be reliably distinguished from genuine observations. Their history is not destructively guessed or rewritten. Re-add such a manual entry to reset it to the corrected defaults, or let a real decode replace it.

## Offline validation

Three new contracts cover logbook fields, metadata revisions and manual telemetry. The lookup oracle compiles upstream ADIF itself and uses its actual find/order behavior, including export/reload comparison, scrambled QSO dates, empty-field fallback and portable identities. Store tests cover duplicate imports, transaction rollback, editing without duplicate rows, unrelated writes and export failure after commit. Manual tests compare Qt's actual invalid-time semantics and session round-tripping.

Native UI checks exercise the real Add Station path, zero placeholders/API UTC, logged-grid/name/comment/worked/date display, edits visible on tick, explicit empty contact overrides, independent portable calls, manual re-add and live decode replacement. Saved preferred widths, width lock and split proportions remain unchanged. Complete Release/Debug/ASan/UBSan results and package checks are recorded with the release.

This revision does not change modem encoding, TCI transport, audio gain, the proportional VU/width lock, or inactive CW ID. Tests use isolated files/profiles, synthetic audio and loopback mocks; no other app, physical audio device, radio connection or RF transmission is used. macOS arm64, minimum macOS 27.3; ad-hoc signed, not notarized. Cross-platform and physical-radio acceptance remain outside offline validation.
