# Importing original JS8Call

Use **File → Import Original JS8Call Settings and History…** in Pro 0.10.

1. Choose the original JS8Call `.ini` file. This checkout stores an INI named after the application (normally `JS8Call.ini`) in Qt's configuration directory. Named original rig instances use the corresponding application-name suffix.
2. Choose **Current active configuration**, or an alternative saved under upstream's `MultiSettings` group.
3. Choose the original data directory containing `inbox.db3`, `js8call_log.adi` or `js8call.log`, and optional `ALL.TXT` / `DIRECTED.TXT`. Leave this empty for settings-only import.
4. Enter a new Pro rig workspace name and use **Review Settings** to inspect mappings and warnings. Import creates a separate workspace under Pro's `rigs/` directory; an existing destination is rejected.
5. After import, read `IMPORT-REPORT.txt`. The dialog offers to restart Pro in the new workspace. It can also be opened later with `--rig-name "Imported JS8Call"` (substitute the chosen name).

The importer reads source files without modifying their contents. A SQLite backup snapshot includes committed WAL data and preserves original inbox IDs, JSON metadata and group delivery receipts. It builds the whole destination in a staging directory, then renames it into place. Failed imports remove their staging directory. For a consistent snapshot of INI and text logs across the operation, close the original client before importing.

Supported settings include station identity/information/status; group/allow/block lists; messaging text and intervals; HB networking/ACK and policy; compatible rig model/CAT/PTT/serial/split fields; API/reporting endpoints; console frequency/offset/speed; font point sizes; station hopping windows and working frequencies; calibration/hold PTT, message/UI preferences, regional frequencies, notification categories/paths and TX/tune band-level memories. The PTT program remains archived and must be configured manually. Original custom Qt enum, StationList and FrequencyList stream formats have private non-GUI readers. Native Pro settings are written with wxFileConfig, not by directly copying Qt's INI representation.

Saved macros become saved messages. JS8 QSO records import from length-delimited ADIF, with CSV fallback if ADIF is absent. Duplicate normalized records are skipped. Other modes and invalid records stay in the source archive and are listed in the report; they are not relabeled as JS8. Additional valid ADIF fields now retain their names/values in Pro storage and exports and can be edited from the logbook. Invalid/reserved fields remain archived with warnings. Cached calls retain UTC, grid, SNR, drift, offset, mode and ACK time. The receive transcript is restored as plain text. Display aging preferences still apply to cached activity.

`original-js8call/` retains the source INI, inbox snapshot and available original logs. Pro's working inbox, logbook, exports and saved-message tables are independent. ALL.TXT/DIRECTED.TXT are copied into the new working directory as well. No merge into an existing Pro workspace is performed.

Imported RX/CAT/TX start stopped/disconnected/disarmed. Automatic hopping, AUTO startup, reporting, external loggers and API transports/request acceptance start off. Their endpoint/rule preferences are retained where supported. Original Qt audio device names cannot reliably identify PortAudio devices, so select RX/TX devices in Audio settings. Unsupported settings and unmatched models are reported explicitly. CW ID is not implemented or imported.

Tests write fixtures with the unchanged upstream StationList/FrequencyList implementations and enum metadata, then read them through the importer. Additional fixtures cover named configurations, wxConfig readback, WAL snapshots/receipts, ADIF delimiters/duplicates, CSV, cached history, unchanged source files, destination protection and failed-import cleanup. These tests use temporary data only.

Audio channel preferences retain original Left/Mono, Right and Both output values; Both maps to Pro’s stereo output routing. Input maps Left/Mono or Right. Device selection still requires confirmation because Qt and PortAudio device identifiers differ.

The improved fork's normalized `inbox_v2` history is supported by explicit import. Its current rows take precedence over the retained legacy table, including an empty current inbox. Conversion touches only the working snapshot; the archived source snapshot retains both tables. IDs, delivery receipts and metadata are preserved. Backup targets use a self-contained journal format so archives can be opened read-only without WAL sidecars. A malformed v2 schema aborts import instead of silently reverting to stale v1 rows.
