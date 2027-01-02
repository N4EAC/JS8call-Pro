# JS8call Pro — BETA 1

A standalone wxWidgets desktop client derived from [JS8Call](https://github.com/js8call/js8call), with the original JS8 wire codec and a native C++ modem integration. This is an unofficial beta, independently developed from upstream JS8Call. Full feature parity and field validation remain in progress.

![JS8call Pro BETA 1](docs/images/beta1-interface.png)

**Version:** 0.21.5 · **Release:** [BETA 1](https://github.com/N4EAC/JS8call-Pro/releases/tag/v0.21.5-beta.1.17)

## Current update

BETA 1.17 fixes false map contacts from text mentions by carrying the encoder’s actual recipient into started-frame telemetry. Outgoing history is bounded, operator changes clear stale links, older/partial decodes preserve correct state, and corrupt map rasters are discarded with backoff. Existing settings, panel widths and wire output remain. [Review and regression evidence](docs/js8call-pro/BETA-1.17-MAP-DEFECTS.md).

BETA 1.16 adds Ultra (60), ID 8, and labels the existing Turbo/ID 2 as Turbo (40), matching Android 1.5. Independent offline frame/tone and PCM checks cover both directions. Station identity moves to the title bar; SETTINGS/MAP replace its field and TX uses a blinking block cursor. The independent offline station map has contact links, heartbeat/CQ markers, callsign tags, collection controls, four themes, manual pan/zoom, four-second automatic focus and PNG screenshots. Optional visible street tiles add roads/local names; GRID and TIME ZONES add Maidenhead locators and standard UTC-offset regions. [Details and limits](docs/js8call-pro/BETA-1.16-SPEEDS-AND-MAP.md).

![Station map with synthetic test stations](docs/images/beta1-map-cyan.png)

BETA 1.15 matches upstream activity-table SNR formatting and millisecond time-drift display. ACK/CQ flag tooltips explain station state, age tooltips show UTC timestamps, and Band Activity message tooltips expose clipped text. Raw telemetry, existing settings and panel widths remain unchanged. [Comparison and checks](docs/js8call-pro/BETA-1.15-ACTIVITY-TELEMETRY.md).

BETA 1.14 matches upstream waterfall wheel tuning, release-position mouse selection and receive-filter menus. Filter minimum widths follow the selected JS8 speed; centering the receive filter no longer retunes the transmit offset. Saved preferences remain; missing filter preferences use upstream defaults. [Source comparison and validation](docs/js8call-pro/BETA-1.14-WATERFALL-CONTROLS.md).

BETA 1.13 corrects logbook metadata to use exact full callsigns and the newest inserted nonempty fields. Log edits refresh activity; live grids precede logged locator fallback in the table, API and log dialog. Manually added stations keep upstream unset/zero defaults rather than local tuning telemetry. [Source comparison and validation](docs/js8call-pro/BETA-1.13-CALL-METADATA.md).

BETA 1.12 adds View → Lock Call Activity Width, initially enabled while retaining the saved width. Unlock it for deliberate resizing. The VU face now keeps its proportions and stays centered instead of stretching with the column. [Layout behavior and checks](docs/js8call-pro/BETA-1.12-METER-LAYOUT.md).

BETA 1.11 fixes a missing bundled HTTPS backend affecting Check Updates and other web services. Report an Issue now opens a reviewed GitHub browser draft with normal sign-in; no token is required. Long reports have an explicit copy-and-paste fallback. [Cause and validation](docs/js8call-pro/BETA-1.11-HTTPS-REPORTING.md).

BETA 1.10 adds UNSELECT beside CLEAR in Call Activity, plus Control → Deselect Station. Deselection retains activity/history and your draft, resumes selection-paused HB, and reapplies normal aging. It fits the existing saved column width. [Selection review](docs/js8call-pro/BETA-1-PARITY-REVIEW-4.md).

BETA 1.9 corrects selected-row aging, unread-inbox retention/flags, five-minute CQ indicators, activity sorting and highlight matching against current upstream. Set the Band Activity auto-clear timer in Settings → Messaging or the table's right-click menu; zero disables it, and selected rows stay visible. Existing saved sort directions are retained through a one-time format migration. [Comparison and offline checks](docs/js8call-pro/BETA-1-PARITY-REVIEW-3.md).

The previous gated weather replies, Help references, themes, profiles and update controls remain. Existing settings, panel widths and the tested 0.21.5 modem/TCI transport are preserved. CW ID remains inactive. Full application/platform/field parity is not claimed.

## Included

- Band Activity on the left, live receive/transmit conversation in the center, Call Activity on the right; saved panel widths and split positions.
- Light/dark/gray themes, scalable console text and selectable monospaced fonts; Monaco is the default where installed, with a platform fallback.
- Compact waterfall, analog level meter with clip indicator, paired RX/TX gain knobs and cycle progress display.
- Upstream message encoding, five JS8 speeds, live decoded activity, directed commands, heartbeat/ACK scheduling, AUTO reply gates, relay/store-and-forward, inbox, saved messages and logging.
- Hamlib CAT/PTT, Commander/HRD drivers and TCI CAT/network audio. Original Windows OmniRig sources are included; Windows operation is unverified.
- Band hopping, import of original settings/history, local API lifecycle events and approved GhostNet presets (GN US 40m/20m/80m).
- Optional enhanced receive search adapted from JS8Call-improved. The standard encoder remains unchanged. Offline corpus results do not establish an on-air sensitivity gain.

CW identification remains inactive. New profiles start with CAT disconnected, RX stopped and TX disarmed. Existing startup preferences are retained; review them before opening the app with equipment connected.

## Download and install

The BETA 1 download is **macOS Apple Silicon (arm64)**, with a declared minimum OS of **macOS 27.3**. It is an optimized **Release** build with an **ad-hoc signature**, without Developer ID signing or notarization. Intel Mac, earlier macOS, Windows and Linux binaries are not provided. Source builds on other systems remain unverified.

Download the ZIP and SHA256SUMS from the release, verify the checksum, extract **JS8call Pro.app**, and copy it into Applications. Quit an older Pro before replacing it. Replacing the bundle does not remove its separately stored settings/history; back up your profile before beta use. No other radio program is required to be replaced or modified. Gatekeeper may block the unsigned-developer download; consult [Apple's per-app opening guidance](https://support.apple.com/guide/mac-help/open-a-mac-app-from-an-unknown-developer-mh40616/mac).

## Build and test

See [BUILDING.md](docs/BUILDING.md). The interface uses wxWidgets; preserved codec and network driver internals use Qt **Core/Network**, without Qt Widgets or the upstream GUI. The root tree retains upstream source required by the Pro build; configure **`pro/`**, not the root project.

The current source is validated with the complete offline regression suite in optimized Release, Debug and ASan/UBSan, plus native UI checks. [Results and limitations](docs/BETA-1.md). Tests use recorded input, synthetic waveforms, temporary files and loopback mocks. Physical radio/RF acceptance, live notification output, real issue submission and production self-update are outside offline validation.

## Configuration

Set callsign/grid in Settings → General. Configure your rig in Settings → Radio and independent RX/TX transports in Settings → Audio. CAT connection, input capture and transmission are explicit actions unless you opt into startup actions. TCI transport details and emulator tests are documented in [pro/tci/README.md](pro/tci/README.md) and [pro/tests/tci_emulator/README.md](pro/tests/tci_emulator/README.md).

Use View → Console Fonts or Settings → UI to select an installed monospaced font for chat and activity tables. Interface labels and buttons retain their UI font. [Font samples](docs/images/console-font-options.png).

## Attribution and license

Derived from JS8Call/WSJT-X, retaining original authorship and license notices. Baseline upstream commit: `a7ff1be0b389d287fdc56e2ea0d06962aa68127d`. Selected receiver/dictionary work derives from [JS8Call-improved](https://github.com/JS8Call-improved/JS8Call-improved), pinned at `537e40595b96b817c6a3d9b9def345da3887edc0`. Pro modifications use **GPL-3.0-or-later**; see [COPYING](COPYING), source-specific notices and [source provenance](docs/PROVENANCE.md). Bundled dependency notices and Homebrew source recipes accompany the app.

Report reproducible issues with Pro version, OS, rig/server version and sanitized logs. Do not include private profiles, credentials or station history unintentionally.
