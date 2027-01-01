# Receive-log parity

Baseline: Pro `v0.21.5-beta.1.5` (`ac1ac31c56f9538b5ec42224edddbe29a7a5eec4`). Reference: the unchanged local upstream JS8Call checkout `a7ff1be0b389d287fdc56e2ea0d06962aa68127d`, particularly `DecodedText::string()`, the decoded-frame callback, `processCommandActivity`, `writeAllTxt` and `writeMsgTxt`.

## ALL.TXT

Raw decoder events are logged before message assembly. Each receive line uses the original `DecodedText::string()` representation followed by the original unpacked frame message: UTC, padded SNR, one-decimal time delta, offset, A/B/C/E speed letter, packed frame, bits and frame text. Spaces, tabs, trailing spaces and UTF-8 are preserved instead of applying Pro's assembled-message/one-line formatter. Partial, low-confidence, unknown and bad-checksum message frames remain in this raw stream.

The date prefix and context-header timestamp use the processing UTC plus the configured drift; the frame's UTC remains the decoder-provided cycle time. The header uses the original twelve-significant-digit MHz representation. It is emitted on the first appended receive record, UTC-date change and explicit Clear ALL.TXT. A dial change alone does not invent a header. The pending context is retained across empty decode passes and log-write failures, so an empty pass cannot consume the first useful header. Existing files are appended, never migrated or rewritten.

Duplicate suppression uses submode plus packed frame, independent of offset and bits, and the original whole-second `QDateTime::secsTo` comparison. Effective boundaries are eight seconds for Normal, five for Fast, three for Turbo and fifteen for Slow. Duplicates do not refresh the acceptance timestamp. Disabled logging still tracks duplicate frames; recorded replay neither writes files nor alters the live log cache.

## DIRECTED.TXT

Command-log metadata is separate from chat text and policy state. Buffered records wait for valid payload/CRC completion, unresolved compound callsigns are held, and each command is emitted once. Heartbeat/CQ conversion follows the upstream command representation, including CQ's command prefix plus its decoded CQ text. This representation is specific to the log; it does not duplicate chat lines.

Each line contains processing UTC plus drift, locale-formatted current dial MHz with six decimals, current selected audio offset, the command header's signed/clamped SNR and the original command/extra/payload construction. It uses the configured EOT string and upstream trailing space when LAST is set. Receive-frequency and final data-frame SNR do not overwrite the selected-offset/header-SNR fields. Internal whitespace is preserved; terminal Unicode whitespace is removed before the EOT exactly as in the original formatter.

Logging observes the decode pipeline independently of message processing. Disk errors are reported through engine status and do not prevent activity, inbox or automatic-reply policy processing. Logging remains governed by Write Logs and excludes replay and missing-frame notices. Session/import display history does not generate new receive records. TX log formatting and QSO export are unchanged by this correction.

## Verification and distribution

Three new contracts compare frame bytes, directed-message bytes and log gating/recovery. The independent reference process compiles unchanged upstream `DecodedText`, `Radio` and `Varicode` sources; its writer expression is extracted from the original UI. Fixtures cover all four speeds, multi-frame and portable callsigns, CQ/HB/SNR/query/MSG, custom EOT, locale, header/CRC timing, Unicode whitespace, duplicate boundaries, midnight/drift, Clear, disabled logging, replay and failed destinations. Existing encoder/recorded-decoder contracts remain included.

The suite now contains 38 tests. Final Release/Debug/sanitizer results accompany the distribution. Tests use contained loopback mocks and recorded/generated samples; no physical audio device or real radio is required. Panel-sizing code and saved preference keys are unchanged. CW identification remains inactive. This fixes the receive-log formatting gap and verifies the listed logging gates; it does not establish complete application/platform/field parity.
