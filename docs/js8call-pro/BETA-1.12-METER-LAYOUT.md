# BETA 1.12 — locked Call Activity width and proportional VU

View → **Lock Call Activity Width** freezes the right-hand Call Activity / VU / gain column at its current saved preferred width. It starts enabled when a profile has no saved lock preference. Existing preferred Band/Call widths and RX/TX split proportions are not reset. Unlock the menu item to drag the right divider deliberately; relock it to retain the newly selected width. The lock is saved per existing user/radio/configuration profile with the panel layout.

Window resizing, maximization and long activity text retain the preferred column width wherever the available space permits. The existing minimum-content limits still apply on small windows; a temporarily constrained width does not overwrite the saved preference. Activity columns still fit their text and scroll horizontally within their pane. The Band/Chat divider and RX/TX divider remain independently adjustable. Hide/show of Call Activity or the waterfall retains the audio controls as before. Reset Frame Sizes remains an explicit way to reset preferred widths; it does not silently unlock the column.

The confirmed drawing defect was `AnalogVuMeter::paint` scaling X and Y independently. The meter now uses one uniform scale and a centered aspect fit of the original 174 × 96 face. Needle angles, dial arcs, fonts, bezel and clip LED retain their geometry at all canvas sizes. Extra width is filled with the selected theme's existing background instead of stretching the face. Meter-row height and gain-knob placement are unchanged; no activity space is taken to make the meter taller.

## Validation scope

Focused offline controls/settings/layout, activity and HTTP/update regressions run in Release, Debug and ASan/UBSan. The native smoke suite verifies locked divider rejection, deliberate unlock/resize, saved lock preference, legacy default, window growth/restoration, text growth, compact layout and hide/show behavior. Aspect-fit tests exercise wide, tall, small and empty canvases and verify centered, bounded rendering with a constant aspect ratio. Native screenshots/checks cover GRAY, LIGHT and DARK.

This is a UI/layout change. The modem, message engine, TCI transport, gains and CW-ID behavior are unchanged. No physical audio device, radio connection, transmission or other application is used by validation. Focused checks are reported for this revision; the full modem/audio soak suite is not repeated for this UI-only change. The tested optimized macOS arm64 bundle includes the BETA 1.11 native HTTPS backend and its packaging self-check. No installed app, real profile or GitHub publication is replaced without authorization for this revision.

The BETA 1.12 installation and GitHub release were explicitly authorized. Installation preserved all five saved profile files byte-for-byte after orderly quit, retained panel widths, and left Pro closed.
