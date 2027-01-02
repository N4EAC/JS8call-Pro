# BETA 1.17 — contact telemetry and map recovery fixes

Baseline: BETA 1.16. This focused review addresses concrete defects in the newly added map while retaining original JS8 encoding and radio/audio behavior.

## Contact identity comes from encoded headers

Pro formerly searched the entire source text for a callsign and treated the first non-local match as a contact. A CQ or other broadcast mentioning K1ABC could create a false contact, while text implicitly addressed to a selected station could link to the wrong mentioned call. Pro now obtains `MessageInfo.dirTo` from the preserved upstream `Varicode::buildMessageFrames` implementation. It follows the actual selected-station/compound/relay routing rules. The encoded recipient is carried in internal frame/completion telemetry, including accepted typeahead updates. Existing public JSON API formats are unchanged.

The map creates an outgoing contact only after a frame has begun, with nonempty transmitted display text and a valid station recipient. Queued, cancelled, Tune, broadcast/group and raw free-data events do not create a callsign contact. The standard original-encoder oracle and Android fixtures still verify frame bits, packed text and all 79 tones; metadata extraction does not change wire encoding. The offline transmitter mock checks that started and completed directed events retain the encoded recipient.

## Bounded history and operator changes

The 1000-station bound previously applied only to incoming activity; outgoing contacts could grow without limit. Both paths now enforce the same least-recent-activity bound. Outgoing contact time refreshes the stored activity time.

Changing the operator's base callsign clears prior contact relationships and pending automatic focus, removes the new operator from remote markers, and retains heard-station locations. An edit to the grid or a portable suffix of the same base call retains contacts. A manual map view remains manual. These operations change only the session map; they do not erase logbook, inbox, activity or saved profile files.

Out-of-order decodes no longer replace newer locations, HB/CQ roles or activity times, nor restart automatic focus. An older valid grid may fill a missing location without regressing newer status. Only complete valid directed messages establish incoming contact; partial/unverified messages do not create contact links.

## Invalid raster recovery

Tile HTTP preflight bounds size/dimensions; the native image loader validates the full raster. A header-valid but corrupt image formerly fell through without being cached or marked failed, causing repeated retries. Native decoding now fails quietly, discards the corrupt disk-cache entry and applies retry backoff while retaining the offline outlines. This avoids repeated image-error dialogs and repeated reads of a poisoned cache entry.

Tests use a loopback server for cache eviction/refetch and a synthetic malformed-raster future in the native UI, with all public tile requests disabled. No production map or radio service is contacted during testing.

## Preservation and validation

New contracts cover encoded recipient selection across all five speeds, mention/broadcast/raw/group/relay/portable cases, queued/started/cancelled event gates, outgoing-history bounds, operator changes, partial/invalid/late decodes, missing-grid recovery and invalid-cache repair. Existing native map interaction/theme/rendering checks remain.

Complete offline Release, Debug and ASan/UBSan results accompany the release, along with extracted-bundle signature/compatibility/TLS/UI checks. Settings, preferred panel widths, geometry, map layers/themes, TX cursor, VU/knobs, waterfall, TCI transport, rig drivers and audio transport implementations are preserved. CW ID remains off. No physical audio device, radio connection, transmission or modification of another application is used. This is a focused defect review, not a claim of complete upstream or field parity.

Local candidate validation: **60/60 tests passed** in optimized Release (79.73 s), Debug (82.99 s) and ASan/UBSan (261.08 s). Native GRAY/LIGHT/DARK and extracted-bundle signature/compatibility/TLS/UI checks passed. [Validation record](BETA-1.17-VALIDATION.json). The same tested optimized build is installed as authorized. All 5 saved profile files remain byte-for-byte unchanged after orderly quit; Pro is left closed. Publication verification is recorded separately.
