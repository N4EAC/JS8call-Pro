# JS8call Pro BETA 1 — 0.21.5

Current revision: **v0.21.5-beta.1.11**, optimized Release.

The macOS package now includes its native Qt HTTPS backend, repairing Check Updates and web services. Missing TLS initialization, HTTP errors and rate limits have actionable diagnostics. Packaged TLS initialization and public GitHub release parsing passed with Homebrew access denied.

Report an Issue no longer requests a token or performs an API POST. Review the report, open a filled-in GitHub draft, sign in normally if asked, then click Submit new issue on GitHub. Long reports are copied in full on the user's explicit action for pasting. The name/email public disclosure remains; Pro does not claim that opening a draft posts an issue. [Cause, behavior and limits](js8call-pro/BETA-1.11-HTTPS-REPORTING.md).

**45/45 regressions passed in Release, Debug and ASan/UBSan**, followed by final focused report/HTTP/update tests in each configuration. Native UI checks passed in GRAY, LIGHT and DARK. The final extracted ZIP matches the tested executable code and passes strict signature/identity/architecture/minimum-OS validation. [Validation](validation.json), [logs](js8call-pro/beta1-report-review/).

Panel sizing, modem/TCI and inactive CW ID are unchanged. No real audio device, radio connection, transmission, browser sign-in or issue submission was performed by validation. macOS arm64, minimum macOS 27.3, ad-hoc signed; not notarized. The authorized local installation preserved all five saved profile files byte-for-byte after orderly quit and left Pro closed. [Installation verification](installation.json).
