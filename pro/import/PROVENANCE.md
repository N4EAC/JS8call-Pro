# Import and band-hopping provenance

Baseline: upstream `js8call/js8call` commit `a7ff1be0b389d287fdc56e2ea0d06962aa68127d`; root sources remain unchanged.

`core/BandHopping.cpp` adapts `MainWindow::tryBandHop` selection rules: UTC wall time, stable ordering by start/until, inclusive endpoints as actually implemented in the source, midnight-spanning ranges and the last matching window. Pro's adapter supplies a modeless 30-second notice, skip/manual-override memory, confirmed CAT and idle queue guards. A busy queue restarts the countdown before the next attempt. Frequency changes use the existing station/CAT path; no new transmitter path is added.

`import/LegacyTypes.h` provides private QtCore stream adapters for original `StationList::Station`, `FrequencyList_v2::Item`, lists and enum fields. Enum encoding follows root `qt_helpers.hpp`'s named C strings, not integer serialization. Type aliases follow root `MetaDataRegistry.cpp` and `RadioMetaType.cpp`. The settings map follows `Configuration::impl::read_settings`/`write_settings`, `MainWindow::readSettings` and `MultiSettings` current/alternative layout. It intentionally does not attempt direct Qt→wx INI substitution.

`tests/LegacySettingsReference.cpp` is an independent fixture writer using original class declarations and enum metadata. Its target compiles unchanged root StationList, FrequencyList, Modes, IARURegions, Bands, Radio and RadioMetaType sources. Factory construction is stubbed for metadata-only use; no factory/radio behavior is tested or invoked there. Original enum stream macros generate its operators. Pro's importer reads the resulting original-format INI in a separate process.

`import/OriginalImport.cpp` uses SQLite's read-only backup API to snapshot committed inbox/WAL data, preserving original schema/JSON IDs and group receipts. Settings/history import creates a new workspace, archives sources and publishes it only after conversion succeeds. Native QSO tables and exports use Pro's existing store. ADIF is parsed by field lengths, CSV supports quoted fields, and unsupported/non-JS8 records stay in the archive/report. No external loggers/reporters or automatic responses are invoked during import.

The implementation does not include CW identification, per the user's correction and the absence of an active CW-ID workflow in this upstream checkout. Existing rig backends may still recognize a radio's CW mode as part of their original CAT protocols; that is unrelated to CW identification.

See [import usage and limitations](README.md), [current compatibility status](../../docs/js8call-pro/PARITY.md), root COPYING and retained source notices.

0.18 adds explicit-import conversion for JS8Call-improved `inbox_v2`, following GPLv3 `JS8_Main/Inbox.cpp` schema/SELECT_COLUMNS/row_to_message at commit `537e40595b96b817c6a3d9b9def345da3887edc0`. Conversion occurs after read-only source backup and archive creation, only in staging. See [continued review](../../docs/js8call-pro/IMPROVED-REVIEW-0.18.md) for authoritative-v2 handling, retained fields/receipts and evidence.
