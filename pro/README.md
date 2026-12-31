# JS8call Pro 0.21.5

This directory is the wxWidgets client. See the [project overview](../README.md), [build instructions](../docs/BUILDING.md), [BETA 1 notes](../docs/BETA-1.md) and [source provenance](../docs/PROVENANCE.md).

The BETA 1 source retains the tested 0.21.5 TCI implementation. Pending 0.21.6 transport experiments are excluded. The UI update adds the smaller waterfall, paired gain controls, console font selection and incremental ordered conversation rendering. CW ID is inactive.

BETA 1 revision `v0.21.5-beta.1.1` resolves the optimized reporting linker error with an out-of-line SpotClient destructor. The downloadable build now uses Release; all 25 tests pass in Release, Debug and ASan/UBSan configurations. Runtime UI/audio/TCI behavior and saved preferences are unchanged.
