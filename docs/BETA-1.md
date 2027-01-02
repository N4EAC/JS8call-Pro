# JS8call Pro BETA 1 — 0.21.5

Current revision: **v0.21.5-beta.1.17**, optimized Release.

Map contacts now follow the recipient returned by the preserved JS8 encoder, including implicit selected-station addressing, compound calls and relay next hops. A callsign merely mentioned in a broadcast no longer creates a link. Started/completed internal frame telemetry retains the encoded recipient; queued/cancelled events do not establish contacts. Existing public JSON API formats and wire output remain unchanged.

Incoming and outgoing map history share the 1000-station bound. Changing the operator's base call clears old contact relationships and remote self-markers. Late decodes preserve newer grid/role/time and focus; partial or invalid messages do not establish contacts. A header-valid corrupt raster is discarded from the tile cache and backed off rather than repeatedly decoded. [Review and source reasoning](js8call-pro/BETA-1.17-MAP-DEFECTS.md).

All **60/60 offline regressions passed** in Release (79.73 s), Debug (82.99 s) and ASan/UBSan (261.08 s). New contracts cover actual recipients across all five speeds, mentioned/broadcast/raw/group/relay/portable cases, event gates, history bounds, operator changes, incomplete/late data and cache eviction. A software-only transmitter mock verifies recipient propagation. Native GRAY/LIGHT/DARK map controls and malformed-raster recovery passed. [Validation record](validation.json).

The extracted app passed signature/architecture/macOS compatibility, HTTPS initialization and native UI checks with Homebrew access denied. Its code section matches the tested Release binary. Installation preserved all 5 saved profile files byte for byte after orderly quit; panel widths, geometry and locks were not reset. Pro was left closed. [Installation verification](installation.json).

Existing Turbo (40)/Ultra (60), map themes/layers, manual/automatic framing and TX block cursor remain. Modem, TCI, rig and audio transport sources, VU/knobs, waterfall and preferred panel layout are unchanged. CW ID stays off. No other app was modified and no physical audio device, radio connection or transmission was used. macOS arm64, minimum macOS 27.3; ad-hoc signed and not notarized. Complete upstream, field and other-platform acceptance remain unverified.

Street detail needs internet or cached visible tiles; public tile services were not contacted by tests. Timezone regions are generalized standard UTC offsets, with DST varying. Map locations require known grids and represent grid-cell centers; station history remains in session memory, bounded to 1000 entries.
