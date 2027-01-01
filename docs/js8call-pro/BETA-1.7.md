# JS8call Pro 0.21.5 — BETA 1.7

This revision includes upstream receive-log formatting plus the console, profile and online-service additions below. The modem waveform, TCI transport and four JS8 speeds remain at the tested 0.21.5 implementation. CW ID remains inactive. Existing settings, station history, absolute output levels and preferred activity-panel widths are retained.

## Console and saved state

- GRAY joins LIGHT and DARK. Console text and highlights meet a 4.5:1 contrast target; VU face, gain knobs and control backdrops follow the theme.
- Window client dimensions, normal position and maximized state are saved. Positions from disconnected monitors are moved onto an available screen.
- The Call Activity column contains the VU and RX/TX knobs below the calls table. Hiding spectrum/waterfall keeps those controls visible and expands Band Activity and chat vertically. Waterfall controls start hidden for new profiles; an existing explicit visibility setting is retained.
- A CLEAR button removes callsigns from Call Activity and preserves subscribed groups. Settings now has a dedicated Groups page.
- TX gain is a relative −24…+24 dB trim around the existing saved absolute output level. The initial trim is 0 dB, at the center. TX and TUNE trims are remembered independently. Effective output is bounded to −60…0 dBFS, and changes use the existing short smoothing ramp.
- The title and `--version` identify the build as BETA 1.7.

## Waterfall performance

The renderer retains the original spectrum-event rate and 512-row history limit. Each new row is rasterized once into a circular bitmap; normal repaints and offset changes reuse it. Resize, zoom, palette and gain changes rebuild the cache. Hidden waterfall releases its bitmap and skips rasterization. History samples use hundredth-dB signed integers, halving retained sample bytes with at most 0.005 dB quantization error. Spectrum averaging uses a rolling power sum instead of repeatedly converting every retained frame. Decoder/audio input is unchanged.

Offline native UI checks exercise cache reuse, retained rows, hide/show, compact/resized/large-font layouts and all three themes. These are functional and operation-count checks; no claim is made about a measured whole-app CPU percentage on a live radio.

## User / radio profiles

File → User / Radio Profiles creates and switches independent users and radios. Each pair owns its station, rig, audio, settings, inbox and history. Configurations remain available inside a radio profile and share that profile's history, as before. New profiles start with defaults. Switching restarts with CAT, RX and TX stopped, while preserving saved startup preferences. The selected user/radio is remembered. The original default profile is available as Original user / Default radio and is not moved or migrated.

Profile layout: the existing root remains unchanged; named users live under `users/<user>/`, with radios in `rigs/<radio>/`. `--user-name` and `--rig-name` select them explicitly. Names reject path traversal. The runtime update helper uses a validated existing profile path for relaunch.

## Notification audio

Settings → Notifications offers per-event WAV selection, notification output device/channel and TEST buttons. A test is a deliberate operator action. Notifications use the local notification output, independently of modem/TCI audio; replay does not notify. They remain opt-in. No audio device was opened during development validation; PCM routing is tested with files and synthetic samples.

## Report an Issue

Help → Report an Issue checks connectivity and posts to N4EAC/JS8call-Pro Issues. Name, valid email, title and details are required. The dialog explains that the report is public, requires consent and shows the complete report before POST PUBLIC ISSUE. It sends the report and build identity only, without automatic logs or radio settings.

GitHub requires authentication to create an issue. Supply a token authorized to write Issues on this repository. Pro does not save it to settings or logs. No GitHub OAuth application or embedded shared token is used. Connectivity, validation, JSON and POST behavior are tested against loopback fixtures; no real issue was created during validation.

## Updates

Help → Check for Updates reads the official public release list, including BETA prereleases, and compares numeric version/revision components. Daily automatic checks can be disabled there. A new version is offered for review; installation always requires confirmation and an idle transmitter. The app checks again after preparing the update.

On macOS arm64, Pro verifies the selected repository asset's SHA-256 digest, extracts into a private staging directory, checks archive paths/symlinks, bundle identity, arm64 architecture, minimum macOS compatibility and strict code-signature integrity. The current distribution is ad-hoc signed, not Developer ID signed or notarized. The SHA-256 digest is obtained through GitHub HTTPS metadata; it is not an independent publisher signature.

The installer waits for Pro to exit, replaces this Pro bundle only and relaunches with CAT/RX/TX stopped. Settings remain outside the app. The temporary previous bundle is removed after startup acknowledgment; failure restores it. No persistent old app version is retained by this updater. Existing manual-install backups are not deleted. The app directory must be writable; no privileged helper is installed. Other platforms require manual installation.

Offline tests use temporary fake app directories and a fake launcher for replacement, acknowledgment, rollback, quoting and old-bundle removal. ZIP fixtures check extraction and escaping symlinks. A production self-update was not performed during offline validation.

## Weather Bulletin

File → Weather Bulletin fetches UTC daily forecast data from Open-Meteo for a station grid (4/6/8 characters) or latitude,longitude. Day 0 is today and days 1–5 are available. The bulletin includes high/low Celsius, precipitation in mm and wind in km/h with direction. Reports are uppercase and identify Open-Meteo. Missing data or unexpected units produce an error rather than fabricated weather.

An opt-in schedule prepares a bulletin every 15–1440 minutes. An empty editable composer receives the draft; a busy composer is preserved and the result remains available in Weather Bulletin. This initial implementation is draft-only: it does not arm TX or automatically answer on-air WX?/WIND? requests. The format is inspired by WD5EED's bulletin service; this implementation does not impersonate that station or implement its email gateway. No live forecast or RF test was required for validation.

References: [WD5EED JS8Call service](https://wd5eed.com/js8call/), [Open-Meteo forecast API](https://open-meteo.com/en/docs), [GitHub issue API](https://docs.github.com/en/rest/issues/issues#create-an-issue), [GitHub releases API](https://docs.github.com/en/rest/releases/releases#list-releases).
