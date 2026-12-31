# JS8call Pro BETA 1 — 0.21.5

Current revision: **v0.21.5-beta.1.2**, optimized Release. Earlier source tags are retained without rewriting history.

## Parity fixes

- Relayed QUERY MSG accepts its normal return-path markers, validates the complete ID token and preserves private-recipient authorization and successful-delivery bookkeeping.
- Relay command aliases use the preserved command catalogue, avoiding unintended inbox messages or ACK loops.
- QUERY CALL distinguishes portable suffixes while retaining exact/base lookup.
- Inbox offers prioritize an exact callsign, skip blank messages, apply the original strict group timestamp floor and preserve per-recipient receipts.
- Open directed/compound receive buffers inhibit new HB ACKs until completion/expiry; ordinary eligible direct replies retain their narrower guard.
- TX queues match upstream priority classes and newest-first equal-priority enqueue timestamps, including drift and confirmation. Pro keeps a strict comparator instead of copying the upstream mixed-priority/date comparator inconsistency.
- Band-activity API snapshots return the latest frame at a shared offset across speeds.

[Detailed comparison, validation and source patch](js8call-pro/BETA-1-PARITY-REVIEW.md).

## Validation

**31/31 tests pass in optimized Release, Debug and ASan/UBSan**. Sanitizer leak detection is disabled. Tests use recorded/synthetic data and contained loopback mock/emulator sockets; external networking and radio ports 40001/50001/60000 are blocked. Relayed requests/replies round-trip through packed frames and CRC checks in all four JS8 speeds. Inbox fixtures also compile the unchanged original Inbox implementation. See [machine-readable results](validation.json).

Panel/layout, fonts, preference serialization, modem/encoder and audio/TCI transport sources are unchanged. CW identification remains inactive. No real radio, sound device or other application is used by the release work. The historical BETA 1 UI update supplied the shorter waterfall, paired gain knobs and selectable monospaced console fonts; these remain present. The optimized reporting-destructor linker correction is retained.

## Distribution limits

The download is **macOS arm64**, with a declared minimum OS of **27.3**, ad-hoc signed and not Developer ID signed/notarized. Physical CAT/PTT/RF audio, field/overnight endurance, other OS execution and complete application parity remain unverified. The offline emulator does not certify RF audio with every server. Original license notices, bundled dependency source recipes and exact tagged Pro source accompany the distribution.

The authorized local installation of this revision preserved all profile-file hashes, including saved panel preferences, and verified the installed executable/signature. The app was not launched; no radio connection or transmission occurred. A rollback bundle was retained separately.
