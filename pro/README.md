# JS8call Pro 0.21.5 — BETA 1

The wxWidgets client is built from this directory. See the [project overview](../README.md), [build instructions](../docs/BUILDING.md) and [BETA 1 notes](../docs/BETA-1.md).

Revision `v0.21.5-beta.1.3` corrects main receive routing while keeping all activity decodes, enables simultaneous JS8 decoding by default, reveals incoming Unicode text at 180 ms intervals, forces uppercase TX entry, restores upstream CQ fallback/legacy normalization, improves the compact analog VU and removes LOCAL from TX meter/waterfall labels. Previously printed conversation history remains visible. [Receive behavior and offline checks](../docs/js8call-pro/RECEIVE-VIEW.md).

All 32 offline regressions pass in optimized Release and Debug. The final optimized native UI smoke test passes, including retained conversation history. The previous 31-test sanitizer run is historical evidence and was not repeated for this revision. Modem/wire encoding and audio/TCI transport are unchanged. Panel-width settings are preserved and CW identification remains inactive. The four existing JS8 speeds remain.
