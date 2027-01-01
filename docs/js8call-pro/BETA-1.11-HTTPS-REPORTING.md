# BETA 1.11 — HTTPS and token-free issue reporting

## Confirmed cause

A profile-free HTTPS probe using the installed BETA 1.10 Qt frameworks reproduced `No functional TLS backend was found`, `TLS initialization failed`, and HTTP status zero. The public GitHub releases endpoint returned HTTP 200 using the same API version header outside Pro. The app bundle contained QtNetwork but no Qt TLS backend plugin. This affected Check Updates, the old Report an Issue API flow, and other HTTPS services. The failure was a Pro packaging defect, not evidence of a GitHub account or radio configuration problem.

The macOS packager now includes the native Qt SecureTransport backend in `Contents/PlugIns/tls`, bundles/rewrites/signs its dependencies and includes `Contents/Resources/qt.conf` pointing at the bundle plugin directory. Packaging refuses a missing backend and runs a profile-free offline TLS initialization check before completing. A repaired-bundle TLS check passed with all Homebrew reads denied; a profile-free read-only public GitHub releases request and release parsing passed using bundled dependencies. No certificate validation is bypassed.

## Report an Issue

The dialog no longer asks for or sends a GitHub token and makes no GitHub API POST. Users enter the same required name, email, title and details and accept the public-report disclosure, then review the exact report. OPEN DRAFT ON GITHUB opens the official repository's new-issue page with the title/body filled in. GitHub handles normal account sign-in; users finish by clicking Submit new issue there. Pro explicitly says that it has not posted the issue and retains the entered fields while its dialog remains open.

Reports with an encoded URL above 6,000 bytes use COPY REPORT & OPEN GITHUB. The full body is copied only on the user's explicit action, and the browser opens a title-filled draft. Users paste the body and submit there. COPY REPORT is also available for normal reports. URL encoding preserves Unicode, plus signs, newlines and reserved characters; no details are silently truncated. Clipboard/browser failures retain the report and provide actionable messages. Closing the dialog still discards its unsaved fields.

No token provisioning, embedded maintainer credential, hosted submission service or new GitHub application registration is required. A GitHub account/sign-in is still required to publish an issue on GitHub. No actual issue was posted during testing and no user's browser session was opened.

## Updates and diagnostics

Public update checks require no token. Missing TLS support, HTTP errors, rate limits and network failures now have distinct error text instead of the former ambiguous issue-submission warning. `--check-tls` verifies HTTPS initialization offline; `--check-github` makes one read-only public release-list request and parses it. Both exit before loading profiles, setting up radios or audio, and never transmit. The latter requires network access; it is not part of the offline regression suite.

Offline tests cover report validation/consent, encoding/injection boundaries, full long-report preservation, update selection and rollback, alongside the existing complete suite and native layout checks. Test counts/results are recorded in `pro/build/beta1-report-review`. A public issue submission, interactive browser sign-in and production self-update are not performed as tests.

Saved settings, panel sizing code, modem/TCI transport and inactive CW ID remain unchanged. BETA 1.11 installation and GitHub publication were explicitly authorized. The local installation preserved all five saved profile files byte-for-byte after orderly quit and left Pro closed.

References: [GitHub new-issue URL queries](https://docs.github.com/en/issues/tracking-your-work-with-issues/using-issues/creating-an-issue), [Qt deployment](https://doc.qt.io/qt-6/macos-deployment.html), [qt.conf paths](https://doc.qt.io/qt-6/qt-conf.html).
