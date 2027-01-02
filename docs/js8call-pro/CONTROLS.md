# BETA 1.17 map/contact defect follow-up

Contact links follow the encoder’s actual recipient, history is bounded on both paths, operator changes and late/partial decodes preserve correct map state, and malformed tiles are evicted with backoff. [Details](BETA-1.17-MAP-DEFECTS.md).

# BETA 1.16 speeds and station map

Turbo (40) retains ID 2; Ultra (60), ID 8, adds four-second modem support. Station identity moves into the title bar; SETTINGS/MAP replace its header field. The independent offline station map has themes, collection gates, manual/automatic framing and PNG capture. [Details and limits](BETA-1.16-SPEEDS-AND-MAP.md).

# BETA 1.15 activity telemetry follow-up

Activity tables now match upstream SNR padding/range and millisecond drift display, with flag/age/full-message tooltips. Saved settings and panel widths are retained. [Details](BETA-1.15-ACTIVITY-TELEMETRY.md).

# BETA 1.14 — waterfall and receive filters

Waterfall wheel tunes on the 10-Hz grid; Control/Command wheel tunes 1 Hz. Press/drag/release selects the release position. Right-click for mode-valid filter-width presets and filter enable/center controls. Activity filter centering leaves the transmit offset unchanged. Minimum widths are Normal 70, Fast 112, Turbo 224 and Slow 45 Hz. [Defaults, source evidence and validation](BETA-1.14-WATERFALL-CONTROLS.md).

# BETA 1.13 — logbook metadata and manual stations

Call Activity resolves exact full-callsign logbook details in newest insertion order, field by field, and refreshes after log edits. Grid shows four characters; hover for the full locator, or hover the worked marker for Last Logged. Add Station now uses upstream unset/zero defaults rather than copying local radio telemetry; its zero signal values and now age are placeholders. [Parity details and earlier-review correction](BETA-1.13-CALL-METADATA.md).

# BETA 1.12 — right-column width lock

View → Lock Call Activity Width is initially enabled. It preserves the current saved width; uncheck it to drag the divider, then recheck to freeze the new width. The VU face always preserves its aspect ratio. [Behavior and checks](BETA-1.12-METER-LAYOUT.md).

# BETA 1.11 — HTTPS and issue reporting

Help → Report an Issue no longer requests a token. Review the report and open a GitHub draft; sign in normally and click Submit new issue there. The required public name/email disclosure remains. Long reports use an explicit copy-and-open action. Check Updates uses bundled native HTTPS; errors distinguish missing TLS, HTTP, rate limits and connectivity. [Details](BETA-1.11-HTTPS-REPORTING.md).

# BETA 1.10 — station deselection

UNSELECT is beside CLEAR under Call Activity. Control → Deselect Station and the activity right-click menu provide the same action. It removes selection without deleting callsigns, subscribed groups, inbox messages, history or draft text. It clears both activity-table selections and the selected-QSO start-time cache; normal aging and paused HB resume. UNSELECT/CLEAR use equal-width buttons within the existing Call Activity column. [Review](BETA-1-PARITY-REVIEW-4.md).

# JS8call Pro BETA 1 controls comparison

Reference: local upstream commit `a7ff1be0b389d287fdc56e2ea0d06962aa68127d`. Compared `mainwindow.ui`, `mainwindow.cpp`, `TransmitTextEdit.cpp`, `Configuration.cpp`, `Configuration.ui`, `widegraph.cpp` and `widegraph.ui`, including the generated [source inventories](inventory/SURFACES.md). Root upstream files are unchanged. A source inventory includes dormant and conditional code; it is not a list of missing active features.

## BETA 1.9 activity parity follow-up

Selected-row aging, unread-inbox retention/flags, CQ expiry, activity sorts, highlight matching and display age formatting now follow current upstream. The Band Activity timer is clearly labeled in Settings → Messaging and available in the table context menu. Existing sort directions migrate without changing saved profile files during installation. See the [new comparison](BETA-1-PARITY-REVIEW-3.md). Older sections below are historical.

## BETA 1 source parity follow-up

Seven confirmed relay, inbox, portable-identity, heartbeat-buffer, queue-order and API-snapshot gaps are corrected in the source. All 31 tests pass in optimized Release, Debug and ASan/UBSan (leak detection disabled). Panel/settings code, audio/TCI and wire encoding are unchanged; CW ID is inactive. The tested follow-up is now installed and published as BETA 1 revision `v0.21.5-beta.1.2`; saved profile hashes are unchanged. See the [current review and evidence](BETA-1-PARITY-REVIEW.md). Earlier version sections below retain historical validation results.

## 0.21.1 AetherSDR transport follow-up

The installed app was still 0.20.0; this update includes 0.21 changes plus low-latency TCI TCP delivery and persistent per-transmission source-level/sample-count/clock-gap diagnostics. The new three-second stereo tone test preserves all 144,000 samples exactly with correct pitch, phase, duration and RMS. This establishes local transport fidelity, not RF acceptance. [Investigation, tests and installation](VERIFICATION-0.21.1.md).

## 0.21 TCI resilience, fault visibility and TX audio display

TCI TX uses a bounded 32,768-frame mono reserve, primed at 16,384 frames, to absorb burst clock requests without inserting gaps into a started waveform. Stereo requests still count interleaved samples and duplicate each real mono frame once per channel. Real starvation/disconnection still stops transmission. Audio or CAT faults remain visible as **TX FAULT**, with the reason retained through cleanup and logged after radio release. Successful CQ/Tune completion leaves TX armed.

The existing VU and waterfall display local submitted TX audio after output attenuation, including Tune. TX spectra are red, history has a red edge marker and the label explicitly says **LOCAL**; this is not RF feedback. Split/Fake It compensation places the displayed spectrum at the receive-dial audio offset. The knob below the VU continues to control input gain. No panel dimensions or stored gains are changed.

Long RX text wraps visually without inserting extra message entries/timestamps. Message buffers now follow decoded frequency drift as upstream does, avoiding fragmentation after cumulative drift. Missing on-air frames are not reconstructed. CW ID remains excluded. [Verification and outstanding acceptance checks](VERIFICATION-0.21.md).

## 0.20 evaluated receiver improvements

Standard now uses finite confidence guards. Opt-in **Options → Enhanced RX Search (more CPU)** preserves the standard pass and adds nonduplicate results from the adapted fork receiver. The 81-window comparison recovered 41/64 known generated frames versus 38/64 before, preserved all baseline telemetry and observed no unexpected generated frames. This limited corpus is not a field sensitivity/false-positive guarantee. The deprecated MULTI API command now controls Pro's real selector; GET_CONFIG reports MULTI_DECODER and ENHANCED_RX. [Evaluation and implementation](DECODER-REVIEW-0.20.md), [verification](VERIFICATION-0.20.md). Panel preferences and CW ID exclusion remain.

## 0.19 lifecycle, confirmation and approved GhostNet presets

Worker-originated TX.START/TX.END and ordered PTT telemetry now follow logical message boundaries, including Halt/faults, held/multi-frame TX and VOX; Tune and pre-key cancellations are excluded. Remote AUTO confirmation shares the local approval queue with first-wins resolution. Approved GN US 40m/20m/80m presets use 7.107/14.107/3.575 MHz and the normal CAT path. Saved panel dimensions are preserved and CW ID stays excluded. [Review and adaptations](IMPROVED-REVIEW-0.19.md), [verification](VERIFICATION-0.19.md).

## 0.18 continued fork review

Added 18 remote controls/queries for configuration, AUTO/HB policy, groups, filter, free channels, PTT, queue depth and version/OS. Speed-change refusals use the fork's error schema while successful replies retain the original schema. Improved-fork normalized v2 inbox history imports from an isolated snapshot, preserving IDs and receipts; WAL snapshots are self-contained. Open inboxes refresh without losing selection or unfinished filter edits. [Detailed comparison and adaptations](IMPROVED-REVIEW-0.18.md), [verification](VERIFICATION-0.18.md). Preferred panel dimensions are preserved; CW ID remains excluded.

## 0.17 improved-fork review and messaging corrections

Ported the dictionary mapped-length correction without changing transmitted frames or tones. Added six compatible API commands for deselection, clearing, spot, Tune and Halt; Tune retains explicit TX permission and protected composer guards. Inbox callsign scope is visible and resettable. Queued Tune state and idle Clear Receive/Clear All composer behavior were corrected. [Pinned source review and deferred work](IMPROVED-REVIEW-0.17.md), [verification](VERIFICATION-0.17.md). Main panel sizes are preserved; CW ID stays excluded.

## 0.16 command, selection and settings recheck

Corrected full-callsign weighted allcall cooldowns, idle command drop/recovery, displayed-traffic timer resets before AUTO list filtering, Turbo HB timer/menu state, upstream SNR formatting and stable HEARING ties. Activity selection/deselection and double-click insertion now follow source behavior. QSO defaults use station-selection time, blank group/report fields and chronological timestamps. New profiles inherit the original STATUS template; saved explicit values remain unchanged. Settings labels describe zero/on-demand intervals and HB-pause/CQ-stop behavior.

[Source comparison](REVIEW-0.16.md), [verification](VERIFICATION-0.16.md). Preferred panel dimensions and CW ID exclusion are preserved.

## 0.15 resolution of the workflow findings

| Surface | Implemented behavior |
| --- | --- |
| HB/CQ station selection | Selecting a station stops/unchecks HB and remembers its paused state, stops CQ without remembering it, and clears periodic queued messages. Deselecting restarts HB with a fresh interval; CQ stays stopped. The HB caption identifies the paused state. Explicit stop/shutdown/watchdog cannot resurrect paused HB. |
| Repeat clock | New profiles use zero/on-demand HB and CQ intervals. Existing saved intervals are read unchanged. Deadlines use the strictly next submode boundary plus one second, with the configured clock drift, and no random extra period. Frame preparation resets CQ only, matching the pinned checkout's disabled `JS8HB_RESET_HB_TIMER_ON_TX` branch. Logical TX stop resets both timers; manual Halt clears the composer, preserves mode selections and reschedules, whereas shutdown/watchdog cancels automation. |
| CQ button/menu | With a repeat interval selected, CQ toggles its timer without changing the draft. On-demand and Send CQ Now use the usual macro insertion/immediate-send preference. A repeat cannot invent a 15-minute interval. |
| Channel choice | All live band frames contribute 30-second occupancy, including incomplete/unidentified activity. Uses current-offset and 120-second/10-Hz directed-cache exemptions, 50-Hz exclusion, ten random 500–950 Hz grid trials, then ten random 500–999 Hz continuous trials and a 500-Hz fallback. HB-anywhere/current-at-or-below-1000 rules and ACK channel selection remain distinct as upstream. |
| TX offset display | Automatic queued/transmitting messages show their actual offset in the field, waterfall cursor/filter and API frequency snapshots/events. Every terminal state restores the operator's RX offset. The engine's receive target and stored settings remain unchanged; unrelated/older terminal events cannot clear a newer display override. |
| Queue permission/composer | AUTO-on unarmed or unavailable-output replies are visible for review. Outgoing HB/replies do not require RX monitoring to remain on. TX enable, valid identity, watchdog/approval, output and radio-readback checks still apply. Upstream's start-message toggle does not enable its separate TX-permission control; the earlier 0.14 arming assumption was corrected. |

[Verification](VERIFICATION-0.15.md). Panel-size preferences and CW ID exclusion remain unchanged. This resolves the five findings in [the 0.14 recheck](REVIEW-0.14.md); physical RF/platform acceptance limits below still apply.

## 0.14 composer and directed workflow recheck

Immediate HB preparation and queued automatic messages now appear in the TX composer, fixed directed queries no longer inherit spurious payload placeholders from codec buffering flags, and Band/Call Activity exposes directed commands including SNR?. Ordinary macros insert; directed templates replace. Empty INFO/STATUS, aged SNR and @ALLCALL restrictions follow source controls. Prepared heartbeat text retains its station prefix and selected offset. Preferred panel dimensions and CW ID exclusion are preserved.

The [detailed recheck](REVIEW-0.14.md) distinguishes these completed changes from still-open timer pause/resume, repeat-deadline/default, automatic-offset display, free-channel selection and explicit-arm behavior differences. Earlier broad parity tables must be read with these findings. [Verification](VERIFICATION-0.14.md).

## 0.13.1 focused button correction

The focus rectangle now explicitly uses a transparent brush. Previously the solid TX-indicator (or dropdown/HALT adornment) brush could fill the focus rectangle over the caption after a click. Native smoke checks render TX ENABLE and TX ARMED with focus and their indicator in both themes and assert visible caption pixels. The check fails before the brush correction and passes afterward. No radio/PTT behavior or panel dimensions change. [Verification](VERIFICATION-0.13.1.md).

## 0.13 TCI transmit and reconnect corrections

- Mono RX negotiation remains strict. TX_CHRONO accepts mono or stereo uncompressed 48 kHz pacing. Stereo length is the total interleaved sample count: a 2,048-sample request consumes 1,024 mono frames and duplicates each frame into both channels, preserving the request counter and pacing. Partial drain packets zero-pad the remaining frames; odd stereo counts are rejected.
- After a failed PTT release, transmission remains inhibited until reconnect successfully commands OFF and obtains fresh readback. Both the worker's active flag and published transmit state reset together. Failed OFF commands, read errors or a radio still reporting keyed retain the conservative inhibition. TX ENABLE arms without issuing PTT ON.
- Regression fixtures now include AetherSDR-style stereo TX requests, exact ordered PCM comparison, a full stereo modem/AUTO reply, malformed counts and failed-release/reconnect/retransmit sequences. Validation uses loopback servers and fake rigs.
- Panel size preferences and UI layout are unchanged. CW ID remains excluded. See [verification](VERIFICATION-0.13.md).

## Controls carried forward from earlier passes

| Original surface | Pro control / behavior |
| --- | --- |
| Designer shortcuts | All 12 source-defined shortcuts have dispatch mappings, tested by reading the original Designer XML. F2 settings, F3 frequency/clock, F4 waterfall, Shift+F4 waterfall controls, F5 log, F7 band activity, F8 call activity, F11 fullscreen; Ctrl/Cmd+Alt+M/R/B/A focus the composer/receive/band/call panels. |
| Runtime keys | Escape halts; Enter sends from an editable composer, Shift+Enter inserts a newline. F11/F12 with waterfall focus adjust the offset by −/+1 Hz. F1 opens the shortcut reference. Native editing shortcuts remain available; Ctrl/Cmd +/- or wheel resizes the focused console. |
| Composer | Undo/redo/cut/copy/paste/select/clear, restore previous completed message, efficient-word dictionary suggestions, frame count, duration, WPM and character count. Completed directed/menu messages can transmit immediately when TX is armed; incomplete payload templates remain editable. CQ has an interval/countdown context menu like HB. |
| Protected typeahead | Manual free-text transmissions accept insertion, replacement and deletion in unsent text only when repacking leaves every already-reserved wire frame unchanged. Checksummed/buffered messages, automatic messages and final frames are locked. It preserves the logical message ID and progressive transcript. Edits to prepared/sent frames are rejected; compression can make the protected boundary longer than the visually printed prefix. |
| TX QSY | Optional dial/offset changes apply at the next manual message frame, after releasing PTT and confirming CAT. The current waveform is unchanged. This intentionally uses frame boundaries rather than changing a radio during the current waveform. |
| Rig settings | Frequency calibration intercept/slope with inverse readback; hold PTT between frames; optional original-style PTT program with `%1` → `on`/`off` arguments. No shell is used. Explicit CAT-connect/RX-start/TX-on-connect preferences are available and default off. Restore last monitored frequency is optional. |
| Audio | Explicit native macOS permission request/status; independent tune/TX attenuation; optional per-band memories; Both stereo output routing. Input gain remains separately persisted. |
| Activity and persistence | Add station/group, remove activity/contact, selected-station inbox and local message storage, signal-centered filter action, retained band/call/transcript caches and unsent draft. Restoring display history never feeds AUTO or reporters. Window size, splitter, panes, status, tooltips and hidden columns persist. |
| UI and messaging settings | Operator callsign, dynamic station-info gate, reset activity on startup, efficient-word suggestions, standard-message callsign-identification option, directed immediate-send preference. CQ/mycall/primary/secondary colors are configurable separately per theme and checked for contrast. |
| Notifications | Master switch, new-call/directed/ACK/inbox/CQ/HB/worked categories, per-event WAV selections, optional beep fallback. Independent persisted PortAudio notification output and Mono/Left, Right or Both channel selection. File decoding/downmix/routing are tested without playback. WAV playback runs on a bounded background queue with reported device errors; the optional OS beep still uses system alert routing. No notification is played during replay or tests. |
| QSO logbook | Editable additional ADIF NAME=value fields, UTF-8 byte lengths, persistence/import/export, selected-record editing, retained comments and remembered field names. Standard identity/mode/time fields cannot be overridden. |
| Configurations | Clone current/selected, Clone Into an inactive configuration, Reset, Rename, Delete and recoverable backup restore. Replacement/reset is atomic and preserves a settings backup. Active/default restrictions prevent a running configuration from overwriting the operation; switch away before reset/replace/rename. |
| Frequencies | IARU region selection, CSV load/save/merge/reset (`label,frequency[,region]`), alongside the existing editable UTC hopping table. |
| Waterfall | Independent waterfall/spectrum gain and zero, Current/Cumulative/Linear Average spectrum modes, smoothing, FPS, bins per pixel or fit range, QSY center, independent/following filter center and opacity, edited RGB gradient, context actions, decoder markers and automatic-drift controls. Plot rendering is a native implementation; these controls do not imply pixel-identical upstream plotting. |

## 0.12 groups, heard activity and inline identity

| Source behavior / request | Implementation and evidence |
| --- | --- |
| Group membership and permanent group rows, `createGroupCallsignTableRows` / Remove Station | Add Group now changes the subscribed messaging groups instead of only inserting a display row. Remove Group leaves the subscription. Adding/removing @ALLCALL changes the original participation preference while preserving heartbeat exceptions. Groups are canonicalized/deduplicated; @ALLCALL and configured groups appear pinned before ordinary calls, with empty signal/age/grid telemetry. Clearing heard calls retains subscriptions. Native and messaging tests cover join/leave, group SNR/MSG/ACK behavior, ALLCALL membership and blank group telemetry. |
| Remove Station | Removing current activity no longer deletes the saved contact name/comment. The heard-station response cache is cleared for the removed callsign. Signal/offset/speed/drift actions are disabled for synthetic group rows. Native tests verify contact retention. |
| `clearCallActivity` and band `cacheActivity` / `restoreActivity` | Clear Call Activity and Remove Station now update HEARING/QUERY CALL state as well as the UI. Clear All also clears cached heard bands. Runtime band changes cache/restore directly heard stations by band and adjust offsets relative to the new dial. Re-entering a band does not create new receptions, log entries, reports or replies; normal aging still applies to subsequent queries. Tests cover isolation, round-trip restoration, offsets and clearing. Recorded replay and startup/imported display history remain excluded from automatic reply history. |
| UTC and Station appearance | Both use plain native static text in the frequency row; no bordered panel or read-only input field. UTC retains its readable monospaced clock font. Activity/chat preferred widths and RX/TX divider preferences are untouched. Native checks verify the field backgrounds match the surrounding surface and retain the existing compact/28-point font layout checks. |
| Native capture verification | Smoke capture waits for AppKit to apply the final appearance after its theme-switch assertions, avoiding mixed native/custom widget colors in the verification image. This is an isolated test/capture change. |

See [0.12 verification](VERIFICATION-0.12.md), [dark](../../screenshots/pro-parity-dark-0.12.png), [light](../../screenshots/pro-parity-light-0.12.png) and [compact](../../screenshots/pro-compact-0.12.png) views. CW ID remains excluded; modem/codec frames are unchanged.

## 0.11 parity and panel sizing

| Upstream behavior / operator requirement | Implementation and evidence |
| --- | --- |
| Non-modal `confirmThenEnqueueMessage`, `mainwindow.cpp:5209–5232` | Automatic replies needing confirmation now open a non-blocking SEND / DO NOT SEND prompt. DO NOT SEND is the default; Escape, close and the 90-second deadline decline. Approval is revalidated by the engine. Approving/cancelling through Queue withdraws the corresponding prompt without changing that decision. Prompts are presented one at a time with each original deadline retained. The main UI remains enabled. Native tests exercise acceptance, decline, timeout, Escape and external approval withdrawal. |
| Halted-message restoration and AGN, `mainwindow.cpp:5376–5382,5528–5532,9055–9057` | Previous-message history follows decoded frame text actually started, including a halted prefix. AGN does not repeat a queued-but-never-started draft or unsent suffix. Existing checksum/delivery rules still require completed transmission before marking forwarded messages delivered. Native transcript/history checks and messaging regressions cover the new behavior. |
| Remember panel sizes | Band Activity and Call Activity retain independent preferred widths in display-independent units; RX/TX retains its divider share. Hide/show, themes/fonts and window resize preserve those preferences. Extra width goes to chat. Narrow layouts clamp actual dividers while retaining the preferred widths for later expansion. Drag events from nested splitters are scoped to their source. Legacy three-divider ratio preferences migrate when the new keys are absent. |
| Startup restoration | Initial theme/font setup does not write default geometry before saved dimensions are read. Layout writes begin after restoration. Production load/save helpers are round-tripped against an in-memory INI; legacy preference migration is exercised by the native test. |
| Panel limits / compact controls | Horizontal limits reserve the full six-column command grid and side activity panes; vertical limits use measured RX/TX minimums. A non-maximized window grows vertically when required to keep enlarged console fonts and commands usable. Compact toolbar wrapping reserves its second row so Theme/Status stay visible. VU/gain and waterfall retain their prior fixed area. Native checks cover custom drag widths, hide/show, compact resize/expand and 28-point RX/TX fonts. |

[0.11 verification](VERIFICATION-0.11.md), [normal layout](../../screenshots/pro-parity-dark-0.11.png), [compact layout](../../screenshots/pro-compact-0.11.png) and [confirmation prompt](../../screenshots/pro-autoreply-confirmation.png). CW ID remains excluded; modem/encoder frame formats are unchanged.

## 0.10 comparison and corrections

| Upstream behavior | Pro correction and verification |
| --- | --- |
| `mainwindow.cpp:5168`, `buildSavedMessagesMenu` | Saved messages expand macros and insert at the cursor, replacing a selection and adding a separating space when needed. They preserve the surrounding draft and do not invoke immediate transmission. Both the button and saved-message editor use this path; queued transmissions block insertion. Native smoke verifies actual selection/insertion. |
| `buildQueryMenu`, editor context menus and `buildRelayMenu` | Shared directed menu supplies MSG TO:[CALLSIGN] [MESSAGE], QUERY CALL [CALLSIGN]?, QUERY MSG [ID], editable generic queries and value-bearing station/SNR messages. First placeholders are selected for editing. The editor has directed commands, saved messages and an age-filtered Relay via submenu; relay prepends CALL> while preserving the message. Incomplete templates remain in the composer. |
| `confirmThenEnqueueMessage(90, ...)` | Automatic-reply approval expires after 90 seconds; queue shows remaining approval seconds. Accepting at/after the deadline is rejected. Timely approval starts a fresh delivery lifetime. Unit tests cover late approval, timeout and exact-once completion. In 0.10 confirmation was exposed through Queue; the independent non-modal prompt is added in 0.11. |
| QSO logging/API/reporters | A database high-water ID limits new LOG.QSO/logger events to newly inserted records. Old QSOs are not rebroadcast when logging another contact; edits keep their IDs. Regression covers existing history, a new record and an older edit. |
| Original audio settings | Import preserves Right input and Both stereo output, verified by the independently compiled original Qt settings writer. |
| Selected-call message history | Opening history for a call starts with all matching messages, including read messages; the general inbox retains its unread default. |
| Native typography and layout | A shared 11-point interface font, bold uppercase buttons, equal toolbar cells and a two-row/six-column message grid replace per-caption widths and ragged wrapping. Label placement measures rendered glyph ink rather than subtracting descent. Dropdown chevrons, HALT square and TX indicator are separate adornments. User-sized console/activity fonts, numeric clock/dial roles and calibrated plot legends remain independent. Cocoa choice selections are preserved during font changes. Native checks verify button sizes/fonts, normal/compact bounds, both themes and settings round trips. |

See [0.10 verification](VERIFICATION-0.10.md), [dark capture](../../screenshots/pro-parity-dark-0.10.png) and [light capture](../../screenshots/pro-parity-light-0.10.png). CW ID remains excluded. No codec, modem or on-air frame format changes were needed for these fixes.

## 0.9 layout, slot progress and soak

Band Activity is on the left, RECEIVE/TRANSMIT chat is in the center, and Call Activity is on the right. Both horizontal boundaries and the RX/TX divider are draggable and persisted independently; 0.11 retains preferred activity widths across hide/show and resizing. The old two-pane sash preference is not reused as a three-pane width. Hiding either activity panel leaves the chat visible. Activity columns measure their headers and current cell text, with horizontal scrolling when that content exceeds the panel; row heights follow the rendered font/text metrics. Like upstream `mainwindow.cpp:10041–10042`, Time Delta and Speed are optional hidden band columns by default; saved column choices remain respected. The 0.9 wrapping controls and baseline-based alignment are superseded by the equal-cell grid and measured glyph centering described above. VU and gain controls remain fully visible below the activity/chat region.

The status-strip slot bar follows upstream `mainwindow.cpp:4439–4443,4638–4645`: selected-mode period, drift-adjusted UTC modulo that period, elapsed/period seconds, running during RX/actual TX and zero when stopped. Pro paints a smooth millisecond fill while the numeric readout uses integer seconds. Normal/Fast/Turbo/Slow are 15/10/6/30 seconds; MULTI retains the selected speed's period. It is a passive display and does not schedule or key transmissions. Green RX, red TX, blue queued and neutral idle colors follow the existing theme contrast choices.

A 900-second wall-clock soak passed sustained TCI audio/DSP, mock PTT, CAT failure/reconnect, API rebind, persistent messaging and repeated transmit sequencing. See [the soak summary](soak-0.9/summary.json) and [verification record](VERIFICATION-0.9.md). RSS high-water checks passed after warmup; this does not prove absence of every leak. A separate sanitizer build checked memory access and undefined behavior with leak detection disabled.

Visual checks found that relative sleeps made 15-second recorded replay take about 18 seconds. Replay now paces against absolute steady-clock sample deadlines, with responsive cancellation. A real-time regression checks spectra, decoded activity and duration. These changes do not alter wire frames or physical input/output timing.

## macOS input authorization

Pro now checks AVFoundation's audio authorization status and explicitly requests access when undetermined. The bundle contains `NSMicrophoneUsageDescription`. Local RX waits for authorization; denied/restricted status gives directions to System Settings → Privacy & Security → Microphone. Settings → Audio shows status and provides permission/privacy buttons. TCI and recorded replay do not request microphone access. See [Apple's media-capture authorization documentation](https://developer.apple.com/documentation/bundleresources/requesting-authorization-for-media-capture-on-macos).

The isolated `--check-audio /absolute/report.txt` option requests native consent, then measures three seconds of local input. It writes device/format information, received spectrum count and maximum RMS. It opens no radio/output/PTT, saves no raw audio and does not load/save the user's profile. `--audio-input "exact PortAudio name" --audio-input-channel 0` selects a device/channel. Launch the installed bundle through Launch Services so the operating system associates consent with Pro. Settings now explicitly explains that an Allowed/Denied decision suppresses a new native prompt. The Microphone Access button reports an existing grant instead of silently doing nothing, and diagnostics record the actual bundle identifier/path. A user must answer any native consent dialog; the app cannot grant itself permission. macOS privacy settings were not reset or changed by automation. Sample arrival establishes capture operation, not radio/RF interoperability.

## Validation and limits

The full regression run is recorded in [regression-0.20.log](regression-0.20.log). The added recovery suite exercises 20 CAT failure/reconnect and partial-client/API rebind cycles. The existing control/import/transmit suites now cover unsent replacement/deletion, extra ADIF validation/edit/import/export, notification channel routing and profile backup/restore. The independent encoder corpus now has 2,916 cases, including forced-identification and continuation-data choices. Nine recorded receive fixtures still match the unchanged upstream decoder (28 events). The multi-frame tests verify append validation, unchanged reserved tone arrays, future-frame CAT/PTT ordering, held PTT, Halt cleanup and locked buffered messages. All radio/network endpoints in these tests are mocks or loopback fixtures.

The control suite verifies original shortcut coverage, context dispatch, permission gates, output channel routing, highlight contrast, regional frequencies, session serialization, dictionary advice, calibration and PTT helper arguments. Native smoke/captures additionally exercise real wxWidgets construction and layout. The earlier [0.8 installed-app input check](../../screenshots/pro-audio-check-0.8.txt) passed with macOS authorization Allowed, 28 measured spectrum blocks in three seconds and maximum RMS −26.1 dBFS from MacBook Pro Microphone channel 0. No output/PTT or audio saving was used. The check initially reported Not requested and invoked the native request; the later response was Allowed. The agent did not click a consent button or reset privacy permissions. Mocked permission tests alone cannot prove this result.

CW ID is excluded as explicitly requested. Disabled Ultra mode, commented MAIN.* API TODOs and dormant DXCC/principal-prefix settings are not exposed as working features. The original distribution's automatic update URL is not a Pro update service; Help links to upstream releases. Pro preserves theme contrast instead of copying every Qt widget color/font setting or saved Qt binary geometry. The prior receive-WAV pruning/metadata gap was rechecked: this pinned checkout has no active recording/pruning implementation in mainwindow.cpp/Detector; Configuration.cpp copies bundled sample WAVs. It is not an active upstream control to port. Pro’s optional recorded-window export remains its own extension. macOS packaging now bundles non-system libraries/frameworks and includes a dependency/notices manifest; ad-hoc development signing is not notarized public distribution. Overnight/field endurance, Windows/Linux runtime execution and physical CAT/PTT/RF acceptance remain unverified. Physical CAT/PTT and a second-station RF bench check are still required.

## macOS bundle workflow

`python3 pro/packaging/macos_bundle.py pro/build/js8call-pro.app /fresh/staging/JS8call\ Pro.app` copies the app, resolves non-system Mach-O dependencies recursively, rewrites them relative to the bundle, removes Homebrew rpaths, includes installed dependency notices/metadata, signs and verifies the local bundle. It never modifies the dependency installation. Test the resulting app from its new path before installing. The package remains local development output; no Developer ID certificate or notarization is configured.
