# JS8call Pro BETA 1.8 — automatic weather replies

File → Weather Bulletin now has a separate **Automatic replies to directed WX? / WIND? queries** checkbox. It defaults off and is saved in each configuration's `messaging/weatherReplies` setting. It does not enable AUTO, RX, CAT or TX. The existing scheduled weather bulletins remain local drafts.

## Queries

Send normal directed JS8 free text to the responder's full or base callsign:

```
N0CALL WX? EM73AA
N0CALL WIND? EM73AA 1
N0CALL WX? 33.5,-85 2
N0CALL WX?
N0CALL WIND? 1
```

The location accepts a 4/6/8-character Maidenhead grid or latitude,longitude. An omitted location uses the responder's configured station grid. An optional day is 0–5 in UTC; default 0 is today. A day-only request uses the station grid. Only exact WX?/WIND? query syntax qualifies; mentioning a query inside ordinary conversation does not trigger a reply.

WX returns the forecast high/low in Celsius, precipitation in mm, wind in km/h and wind direction. WIND returns wind only. Replies identify Open-Meteo. They are model forecasts, not sensor observations. No email gateway, group broadcast or relay weather service is added.

## Gates and cancellation

Only complete, checksum-valid, sequence-valid, non-missing, confident live messages directly addressed to this station qualify. Self, replay, group, @ALLCALL, unrelated-recipient and relay traffic is excluded.

Before an HTTP request is accepted or started, AUTO and the opt-in must be enabled, live RX running, TX armed and the configured radio ready. The composer must be empty, with no active transmission or receive assembly, and the idle watchdog must be clear. Whitelist/blacklist rules apply.

Forecast fetching runs asynchronously outside the decoder/UI/automation loop, with a 15-second deadline. No RF error message is generated on failure. The completion rechecks current gates, station identity, dial, expiration and request generation. The resulting reply enters the existing automatic message queue at normal priority, with existing confirmation controls. It is not converted into a manual-send draft when TX is unavailable.

The existing transmitter checks the weather request's generation and AUTO/RX/TX/policy gates again while waiting for its slot and during output. HALT, disabling the opt-in/AUTO/RX/TX or changing the station/dial invalidates outstanding work. Disabling and re-enabling a gate cannot revive an obsolete request. A request's two-minute expiry applies before a message starts; it does not truncate a valid multi-frame message already in progress. Operator cancellation and gate changes still stop it through normal PTT/audio cleanup.

Limits are one accepted request per sending base callsign every 30 seconds, five seconds between accepted requests globally, and four outstanding requests. Failed fetches also consume the cooldown, preventing retry floods. Automatic-reply approvals, queue lifetime and watchdog behavior are retained.

## Help references

Help → Weather Help explains syntax, the opt-in, units, limits and gates inside Pro.

Help → GhostNet Reference opens the exact user-supplied [GhostNet version 1.5 PDF](https://github.com/N4EAC/JS8call-Pro/blob/main/docs/ghostnet_version_1.5.pdf) hosted in this repository. The file was copied byte-for-byte from the supplied `docs/ghostnet_version_1.5.pdf`; it was not fetched or rewritten. Its contents are reference material and do not configure Pro or authorize transmission.

## Offline validation

New regression cases cover query parsing, the disabled default, receive/completion/dispatch gates, malformed/replayed/group/relay traffic, expiration, confirmation, stale completions after setting changes, duplicates and queue/rate limits. An asynchronous injected forecast fixture goes through the same formatter, queue and unmodified JS8 encoder/assembler. Both query and reply roundtrips are checked at all four speeds, including a portable callsign, destination and checksum/sequence validation. Transmitter-handoff tests check generation invalidation and distinguish a pre-TX expiry from an already-started multi-frame message.

No live forecast, real radio, physical audio stream or RF transmission is used in these tests. The forecast source and formatting remain those from BETA 1.7. The 0.21.5 TCI transport, panel-sizing rules, saved settings and inactive CW ID are retained.
