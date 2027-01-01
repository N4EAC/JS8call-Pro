# Main receive view

Band Activity and Call Activity continue to consume the full decoded activity stream. The main receive transcript displays only messages explicitly addressed to the configured full callsign or its base callsign, or messages near the selected waterfall audio offset. Own transmitted text remains visible.

Channel association compares dial plus audio offset using the existing JS8 submode receive tolerances: ±10 Hz for Normal/Slow, ±16 Hz for Fast and ±32 Hz for Turbo. History from another band cannot match merely because its audio offset is the same; a dial/offset QSY retaining the same RF channel still matches. Records without dial metadata use their audio offset. This display filter does not narrow the modem's decoding range or alter AUTO reply processing. Mentioning the operator's callsign inside unrelated text does not count as addressing it. Off-channel CQ, heartbeat and group traffic remain available in the activity tables.

Changing the selected offset or configured callsign allows matching retained records into the view. Already printed lines remain in chronological history, and their later fragments continue on the same line, as in upstream. New unrelated off-channel messages stay in the activity tables. Clearing receive history or its normal retention limit removes old records. Imported plain-text history lacks recipient/offset metadata and stays saved without appearing in this view.

Upstream reference: `mainwindow.cpp` in the local original checkout, receive-activity routing around lines 8254–8318 and directed-message display around lines 8715–8752. This is a default parity correction, not a user-selectable decoding restriction.

New matching RX text is revealed in message order, one Unicode character every 180 ms. New fragments extend the existing line. TX echoes and previously decoded history revealed by changing selection display immediately. API receive-text snapshots contain the fully decoded matching text without the display delay.

Offline validation includes the `receive-channel-address-live-text` contract and the isolated native UI smoke test. The contract exercises full/base callsign addressing, false substring matches, unset identity, channel boundaries in every JS8 submode, selection changes, live extensions, interleaved messages, Unicode boundaries and corrections. The native test exercises the production filter and reveal model together, including refresh on waterfall selection changes.

No installation or publication is included in this change. Tests use local mocks and recorded/generated samples; no real radio or audio devices are opened. CW identification remains inactive and panel dimensions are unchanged by this filter.
