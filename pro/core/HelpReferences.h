// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
namespace js8pro {
inline constexpr char ghostNetReferenceUrl[]="https://github.com/N4EAC/JS8call-Pro/blob/main/docs/ghostnet_version_1.5.pdf";
inline constexpr char weatherHelpText[]=R"(WEATHER BULLETINS AND AUTOMATIC REPLIES

File → Weather Bulletin fetches a forecast and can schedule local drafts. Those drafts never arm TX.

To serve queries, enable “Automatic replies to directed WX? / WIND? queries” in that dialog. It is OFF by default and saved per user/radio configuration. Enabling it does not turn on AUTO, RX, CAT or TX.

Send a normal directed JS8 message to this station:
  N0CALL WX? EM73AA
  N0CALL WIND? EM73AA 1
  N0CALL WX? 33.5,-85 2
Replace N0CALL with the receiving station's callsign. Locations accept 4/6/8-character grids or latitude,longitude. Omit the location to use the receiving station's configured grid. An optional day is 0–5 (0 = today UTC); “WX? 1” uses the local grid for tomorrow.

Only complete, valid messages addressed directly to this station's full or base callsign qualify. Group, @ALLCALL, relayed, replayed, incomplete and low-confidence queries are excluded.

Replies require the opt-in, AUTO, live RX, TX armed, a ready radio, an empty composer and no active transmission or idle watchdog. Whitelist/blacklist and automatic-reply confirmation apply. The gates are checked before fetching, after fetching and before sending. HALT, disabling AUTO/the opt-in/RX/TX, or changing dial/station invalidates outstanding replies. Fetch errors never generate an RF error reply.

Limits: one accepted query per sending station every 30 seconds, five seconds between accepted queries globally, four outstanding requests, a 15-second fetch deadline and a two-minute reply lifetime. No delayed manual-send draft is created when TX is unavailable.

Forecasts use Open-Meteo: UTC dates, Celsius, mm and km/h. WX includes high/low temperature, precipitation and wind; WIND includes wind only. These are model forecasts, not local sensor observations. No email gateway is implemented.

Reference format: https://wd5eed.com/js8call/
Forecast source: https://open-meteo.com/
)";
}
