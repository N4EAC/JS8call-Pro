# JS8call Pro BETA 1 — 0.21.5

Current revision: **v0.21.5-beta.1.16**, optimized Release.

Turbo (40) retains ID 2; Ultra (60), ID 8, adds four-second/250-Hz operation in the standard/enhanced modem, scheduler, menus, API, filters and saved history/import. Android 1.5's pinned JS8Core independently matches Pro's frames/flags/tones and decodes Pro's synthetic waveforms; Pro decodes Android-generated PCM in both speeds. Debug testing caught four unwritten Ultra spectrogram tail bins; both Ultra decoders now clear their spectra before filling them. Existing A/B/C/E numerical paths and the wire codec remain unchanged. High-speed heartbeat restrictions remain.

Station identity moves after app/version/build in the title bar. SETTINGS and MAP replace the former Station field. TX uses a full character-width blinking block cursor, preserving native text input and wxWidgets responder behavior.

The separate station map has known-grid positions, contact links/triangles, pixel heartbeat hearts, cyan CQ figures, callsign tags, RED/CYAN/GRAY/GREEN themes, collection while closed, pause/clear/reset, manual pan/zoom, four-second automatic focus and PNG capture. STREETS adds visible road/place-name tiles with caching and no prefetch; it requires internet or a cached view. GRID shows adaptive Maidenhead locators. TIME ZONES uses bundled generalized standard UTC-offset regions, not a live civil-time/DST lookup. Unknown grids are never guessed. Map station data stays in session memory, bounded to 1000 stations. [Detailed behavior, sources and limits](js8call-pro/BETA-1.16-SPEEDS-AND-MAP.md).

All **57/57 offline regressions passed** in Release (82.66 s), Debug (79.82 s) and ASan/UBSan (258.72 s). Tests cover Android interoperability, mode persistence, map role/contact gates, collection/zoom rules, locator/tile geometry and local HTTP caching/data validation. Native LIGHT/DARK/GRAY checks passed, including the real map controls, four map themes, layer/road-fixture rendering, screenshots, block-caret installation and preserved compact layout. Public tile servers, physical audio devices and radios were not used. [Validation record](validation.json).

The extracted distribution passed signature/architecture/macOS compatibility, HTTPS initialization and native UI checks with Homebrew access denied. Its code section and both geographic datasets match tested source. Installation preserved all five saved profile files byte for byte after orderly quit; panel widths, geometry and locks were not reset. Pro was left closed. [Installation verification](installation.json).

TCI, rig and audio transport sources, VU/knob rendering, waterfall and preferred panel-layout implementation are unchanged. CW ID stays off. No other apps were modified and no radio connection or transmission occurred. macOS arm64, minimum macOS 27.3; ad-hoc signed, not notarized. RF and other-platform acceptance remain unverified.

Map previews use synthetic test callsigns. [Grid/timezone preview](images/beta1-map-layers.png). [Street rendering fixture](images/beta1-map-street-fixture.png) uses synthetic TEST ROAD/TEST TOWN tiles, not a real location or downloaded tile archive.
