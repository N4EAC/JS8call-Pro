# Receiver provenance

The standard native wrapper and encoder derive from the root JS8.cpp baseline `a7ff1be0b389d287fdc56e2ea0d06962aa68127d`. Root tracked sources are unchanged. Original notices and GPLv3 COPYING remain.

0.20 adopts JS8Call-improved `bp_math.h` numerical guards and adapts its receive core at `537e40595b96b817c6a3d9b9def345da3887edc0`. `improved/bp_math.h` is unchanged source; `enhanced/` retains source helper headers, FrequencyTracker.cpp and license. Receiver.cpp retains the fork core before its QObject Worker section, changes includes/log category for the native build, and supplies Pro's synchronous four-mode wrapper. Its public encoder is omitted. Standard encoding remains in JS8.cpp.

JS8::Decoder emits the standard pass first and appends nonduplicate enhanced decodes only when requested. Qt Core logging is private; no Qt Widgets, new audio device path, fork GUI worker, Ultra control or CW identification is added. Pinned independent baseline/fork source snapshots, hashes, corpus generator and contracts are under tests/decoder_eval. See [quantitative review](../../docs/js8call-pro/DECODER-REVIEW-0.20.md) for exact scope, tradeoffs and limitations.
