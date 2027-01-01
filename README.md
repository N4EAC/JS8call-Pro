# JS8call Pro — BETA 1

A standalone wxWidgets desktop client derived from [JS8Call](https://github.com/js8call/js8call), with the original JS8 wire codec and a native C++ modem integration. This is an unofficial beta, independently developed from upstream JS8Call. Full feature parity and field validation remain in progress.

![JS8call Pro BETA 1](docs/images/beta1-interface.png)

**Version:** 0.21.5 · **Release:** [BETA 1](https://github.com/N4EAC/JS8call-Pro/releases/tag/v0.21.5-beta.1.5)

## Current update

Dynamic API station values now remain separate from saved settings, with upstream fallback/enable behavior and safe settings editing. Original-settings import retains simultaneous decoding and correctly parses on-disk true/false flags while preserving legacy numeric flags. CQ macro normalization is consistent with CQ actions, and interrupted TX logs contain only text actually sent. [Parity review](docs/js8call-pro/BETA-1-PARITY-REVIEW-2.md).

The LIGHT/DARK VU and knob themes, receive routing, progressive chat and previous messaging fixes remain included. Four JS8 speeds are provided; CW identification remains inactive. Panel widths are preserved.

## Included

- Band Activity on the left, live receive/transmit conversation in the center, Call Activity on the right; saved panel widths and split positions.
- Light/dark themes, scalable console text and selectable monospaced fonts; Monaco is the default where installed, with a platform fallback.
- Compact waterfall, analog level meter with clip indicator, paired RX/TX gain knobs and cycle progress display.
- Upstream message encoding, four JS8 speeds, live decoded activity, directed commands, heartbeat/ACK scheduling, AUTO reply gates, relay/store-and-forward, inbox, saved messages and logging.
- Hamlib CAT/PTT, Commander/HRD drivers and TCI CAT/network audio. Original Windows OmniRig sources are included; Windows operation is unverified.
- Band hopping, import of original settings/history, local API lifecycle events and approved GhostNet presets (GN US 40m/20m/80m).
- Optional enhanced receive search adapted from JS8Call-improved. The standard encoder remains unchanged. Offline corpus results do not establish an on-air sensitivity gain.

CW identification remains inactive. New profiles start with CAT disconnected, RX stopped and TX disarmed. Existing startup preferences are retained; review them before opening the app with equipment connected.

## Download and install

The BETA 1 download is **macOS Apple Silicon (arm64)**, with a declared minimum OS of **macOS 27.3**. It is an optimized **Release** build with an **ad-hoc signature**, without Developer ID signing or notarization. Intel Mac, earlier macOS, Windows and Linux binaries are not provided. Source builds on other systems remain unverified.

Download the ZIP and SHA256SUMS from the release, verify the checksum, extract **JS8call Pro.app**, and copy it into Applications. Quit an older Pro before replacing it. Replacing the bundle does not remove its separately stored settings/history; back up your profile before beta use. No other radio program is required to be replaced or modified. Gatekeeper may block the unsigned-developer download; consult [Apple's per-app opening guidance](https://support.apple.com/guide/mac-help/open-a-mac-app-from-an-unknown-developer-mh40616/mac).

## Build and test

See [BUILDING.md](docs/BUILDING.md). The interface uses wxWidgets; preserved codec and network driver internals use Qt **Core/Network**, without Qt Widgets or the upstream GUI. The root tree retains upstream source required by the Pro build; configure **`pro/`**, not the root project.

The parity source passed **31/31 tests in optimized Release, Debug and ASan/UBSan**, with leak detection disabled for the sanitizer run. Earlier light/dark native smoke checks remain historical evidence; the panel/layout and font code are unchanged. See the [parity review](docs/js8call-pro/BETA-1-PARITY-REVIEW.md). These checks use prerecorded input, synthetic waveforms and mock/local-emulator connections; they do not certify a physical radio, RF output or every TCI server. See [validation and beta limitations](docs/BETA-1.md).

## Configuration

Set callsign/grid in Settings → General. Configure your rig in Settings → Radio and independent RX/TX transports in Settings → Audio. CAT connection, input capture and transmission are explicit actions unless you opt into startup actions. TCI transport details and emulator tests are documented in [pro/tci/README.md](pro/tci/README.md) and [pro/tests/tci_emulator/README.md](pro/tests/tci_emulator/README.md).

Use View → Console Fonts or Settings → UI to select an installed monospaced font for chat and activity tables. Interface labels and buttons retain their UI font. [Font samples](docs/images/console-font-options.png).

## Attribution and license

Derived from JS8Call/WSJT-X, retaining original authorship and license notices. Baseline upstream commit: `a7ff1be0b389d287fdc56e2ea0d06962aa68127d`. Selected receiver/dictionary work derives from [JS8Call-improved](https://github.com/JS8Call-improved/JS8Call-improved), pinned at `537e40595b96b817c6a3d9b9def345da3887edc0`. Pro modifications use **GPL-3.0-or-later**; see [COPYING](COPYING), source-specific notices and [source provenance](docs/PROVENANCE.md). Bundled dependency notices and Homebrew source recipes accompany the app.

Report reproducible issues with Pro version, OS, rig/server version and sanitized logs. Do not include private profiles, credentials or station history unintentionally.
