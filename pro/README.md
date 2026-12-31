# JS8call Pro 0.21.5 — BETA 1

The wxWidgets client is built from this directory. See the [project overview](../README.md), [build instructions](../docs/BUILDING.md) and [BETA 1 notes](../docs/BETA-1.md).

Revision `v0.21.5-beta.1.2` includes seven parity corrections covering relayed stored-message queries and aliases, portable-callsign matching, exact/base/group inbox offers, heartbeat receive-buffer guards, upstream TX priority/timestamp ordering and latest-frame band-activity API snapshots. [Review, tests and source patch](../docs/js8call-pro/BETA-1-PARITY-REVIEW.md).

All 31 tests pass in optimized Release, Debug and ASan/UBSan (leak detection disabled). Wire encoding, modem, audio/TCI transport, fonts, panel layout and saved settings schema are unchanged. CW ID remains inactive. Pending 0.21.6 TCI experiments remain excluded. The optimized reporting-destructor linker fix is retained.
