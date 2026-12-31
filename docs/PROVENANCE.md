# Source provenance

The repository retains upstream JS8Call history and root sources at `a7ff1be0b389d287fdc56e2ea0d06962aa68127d`. The `pro/` subtree contains the standalone wxWidgets adaptation, native state/engine/UI, offline tests and packaging. Original source notices and COPYING are preserved.

Modem/codec, inbox serializers, settings-import formats and selected rig drivers derive from upstream JS8Call/WSJT-X. See source-local PROVENANCE.md files for component detail. Enhanced receiver helpers and dictionary fixes reference JS8Call-improved commit `537e40595b96b817c6a3d9b9def345da3887edc0`; pinned independent receiver fixtures and hashes are included under `pro/tests/decoder_eval/`. Standard wire encoding remains in the baseline modem.

Historical development reports referenced by some component notes are not all included in this public export. Their local diagnostic captures and installation manifests are not required source dependencies. BETA-1.md states the current scope and validation limits.

The macOS bundle contains dependency license notices and exact Homebrew source recipes under `Contents/Resources/ThirdPartyNotices`. The release dependency inventory identifies the packages and included recipe files. Those dependencies retain their own licenses. Pro source is provided in this repository and in the tagged source archive.
