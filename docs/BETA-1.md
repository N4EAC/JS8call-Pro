# JS8call Pro BETA 1 — 0.21.5

Current revision: **v0.21.5-beta.1.10**, optimized Release.

**UNSELECT** is beside CLEAR under Call Activity. Control → Deselect Station and the activity context menu provide the same action. It clears selections from both activity tables and resets the selected-QSO start cache without removing the station, draft, frequency, groups or history. Normal aging resumes immediately; selection-paused HB resumes without restarting repeat CQ. The two buttons share equal dimensions within the existing Call Activity width. [Source comparison and remaining gaps](js8call-pro/BETA-1-PARITY-REVIEW-4.md).

**45/45 offline regressions passed in Release, Debug and ASan/UBSan**, with native UI checks passing in GRAY, LIGHT and DARK. Validation results and limits are recorded in [validation.json](validation.json). Native offline checks exercise actual button/menu/API paths, unidentified selected offsets, immediate aging, HB pause/resume, compact windows, panel restoration and themes. Test logs are under [beta1-unselect-review](js8call-pro/beta1-unselect-review/).

Saved settings and panel-width preferences are retained. CW ID remains inactive, and modem/TCI source is unchanged. No real audio device, radio connection or RF transmission is used for validation. Installation status is recorded separately in [installation.json](installation.json).

Previous activity aging/sorting/highlighting fixes, opt-in weather replies, Help references, themes, profiles, reporting and update controls remain. This is macOS arm64, minimum macOS 27.3, ad-hoc signed without Developer ID/notarization. Full application/platform/field parity is not established. The review documents remaining logbook metadata and manually added-station telemetry differences.
