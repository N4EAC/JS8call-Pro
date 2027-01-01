# BETA 1.15 — activity telemetry presentation

Compared with original JS8Call commit `a7ff1be0b389d287fdc56e2ea0d06962aa68127d`, specifically `varicode.cpp:formatSNR` and `mainwindow.cpp:displayBandActivity/displayCallActivity` (around lines 9930 and 10246–10300). Baseline Pro is BETA 1.14.

Both activity tables now use the preserved original signal-report formatter: signed two-digit values with dB units, and blank text for values outside −60..+60. Pro formerly printed +0/+7 and exposed −64 sentinel values as measured SNR. The raw telemetry and API values remain unchanged.

Time delta now displays integer milliseconds, truncating toward zero as upstream does, rather than rounding to tenths of a second. This retains the source telemetry resolution for values such as −12.9 ms, displayed as −12 ms. Nonfinite/out-of-range imported values are blank to avoid undefined conversion. Raw values and sorting are unchanged.

Call Activity flag tooltips explain upstream priority: Message Available, Hearing Your Station with ACK age, then Calling CQ with age during its five-minute lifetime. ACK flags do not expire. Existing exact-grid and logbook tooltips remain. Activity age tooltips expose the last receive time in explicit UTC; Band Activity also exposes its full message including completion/missing markers, so clipped table text can be read without widening a panel. Groups retain blank telemetry. Manual entries retain upstream zero placeholders; no received timestamp is invented.

The existing full speed names are retained. No columns, panel sizing, saved settings/schema, modem, wire codec, TCI/audio transport or messaging policy changes are made. CW ID remains inactive. The review does not claim full application/field/platform parity; relay/heard-graph presentation remains a separate comparison area.

A new offline telemetry contract covers signed/padded SNR boundaries, sentinel suppression, millisecond truncation, invalid numeric input, UTC timestamps and flag tooltip priorities/expiry. Native checks verify both actual rendered tables, tooltips, sentinel display and unchanged preferred panel widths. Full Release, Debug and ASan/UBSan results and extracted-bundle validation accompany the release. Tests use isolated profiles, synthetic input and loopback mocks; no physical audio, radio or transmission is used.
