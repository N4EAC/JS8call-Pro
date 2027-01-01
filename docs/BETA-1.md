# JS8call Pro BETA 1 — 0.21.5

Current revision: **v0.21.5-beta.1.8**, optimized Release.

- Opt-in automatic WX?/WIND? replies using the existing AUTO, live RX, TX-ready, confirmation, whitelist/blacklist and watchdog gates. The checkbox is off by default in File → Weather Bulletin. Existing scheduled bulletins remain local drafts.
- Async forecast fetching, duplicate/rate limits, stale-request cancellation and a two-minute request lifetime. Confirmation does not extend that lifetime; a valid message already started is not truncated by its request expiry. The transmitter rechecks generation/policy while waiting for a slot and during output.
- Help → Weather Help documents syntax and behavior. Help → GhostNet Reference opens the exact supplied [GhostNet v1.5 PDF](ghostnet_version_1.5.pdf) in this repository. The PDF was published before the Help link and its bytes were verified.

[Query syntax, details and limitations](js8call-pro/WEATHER-REPLIES.md).

**42/42 offline regressions passed in Release, Debug and ASan/UBSan**, plus four focused weather/messaging checks per configuration after the final approval-expiry fix. Native UI checks passed, including Help entries and saved panel sizing. Both query and reply packed-frame roundtrips cover all four speeds and a portable callsign. Forecasts are injected fixtures; no live weather or physical radio/audio/RF test was performed. [Validation](validation.json), [logs](js8call-pro/beta1-weather-review/).

The optimized portable app passes strict signature, identity, architecture and minimum-macOS checks, and its code matches the tested build. Installation preserved all five saved profile files byte-for-byte and left Pro closed. Existing panel widths, settings and inactive CW ID were retained. No other app was modified. The modem/TCI transport and four JS8 speeds remain unchanged. [Installation](installation.json).

The previous [BETA 1.7 features](js8call-pro/BETA-1.7.md) remain. This distribution is macOS arm64, minimum macOS 27.3, ad-hoc signed without Developer ID/notarization. Other platforms and full field acceptance remain unverified.
