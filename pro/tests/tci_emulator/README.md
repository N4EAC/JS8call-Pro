# Aether-compatible TCI test emulator

This is Pro-owned offline test code. It does not launch, link against, patch,
configure or connect to AetherSDR. `Server` binds only an ephemeral IPv4 loopback
port and has no outbound/server-proxy/radio interface. There is no sound-device
I/O. Simulated CAT/PTT commands affect the test object's state only.

The server implements the initialization and control subset used by Pro tests,
mono receive silence and the independent two-channel TX clock. A 5 ms poll with
an absolute 1024/48000-second sample budget retains clock requests after timer
lateness. It accepts Pro's binary replies and passes them to a separate audio
interpreter rather than assuming that Pro's declared channels are authoritative.

`Playback.h` models these saved reference-source decisions:

- Read at most the declared scalar sample count from float32/int16 payloads.
- For float buffers, examine up to 128 pairs. At least 90% approximately equal
  pairs means duplicated stereo, regardless of the channel header.
- Convert the inferred source frames continuously to native 24 kHz mono,
  apply the fixture gain (0.5), quantize and accumulate 128-sample datagrams.

The filter is an independent 96-tap windowed-sinc FIR, **not** Aether's r8brain
resampler. Datagrams are in-memory objects, **not** packets sent to a radio.
The model does not implement VITA-49 headers, the radio's playout buffer, WAN
transport/reordering, GUI/audio-thread scheduling, or every TCI command. It is an
audio-ingress/packetization emulator, not a full AetherSDR replacement. Those
limits prevent a clean model output from establishing clean RF output.

## Reference provenance

The saved public-source snapshot under `tmp/aethersdr-26.12.4` was read only.
It is identified in the prior investigation as release 26.12.4 / commit
`9040a4dd24d1992db8e7cf571ea8d20133d108a9`. The emulator does not compile those files.
Source SHA-256 values used for the interpretation review:

| File | SHA-256 |
| --- | --- |
| TciIoWorker.cpp | `4de07f6027c200298bee24a2d83fbc5be22e95d373f7a78f63db1ac89e8b0ac1` |
| AudioEngine.cpp | `f344fb8cbdf410e40d0b0484791f4b10aa1f0d8bae03fc20d79151911b395308` |
| Resampler.cpp | `fbf659eaae25bed628b78d0f8d0d02e5d43e75a2123889135a7f49d66f9fa046` |

[Reference repository](https://github.com/aethersdr/AetherSDR). The public pinned
source page could not be retrieved by the browsing tool during this pass; the
saved source is the evidence used, not a fresh inspection of an installed app.
The installed server version/behavior has not been independently verified here.

The separate `wsjtReply` adapter follows the published WSJT-X buffer convention:
`onBinaryReceived` allocates twice the declared float count; `readAudioData/load`
fills the valid portion with equal L/R samples. The unused portion is zeroed in
this fixture instead of copying uninitialized storage. Its scalar quantization
and 0.999 full-scale factor follow `load`. **The adapter is not execution of the
complete WSJT-X application**, and it shares no packing helpers with Pro.

- [WSJT-X TX callback](https://github.com/WSJTX/wsjtx/blob/master/Transceiver/TCITransceiver.cpp#L827)
- [WSJT-X load helper](https://github.com/WSJTX/wsjtx/blob/master/Transceiver/TCITransceiver.hpp)
- [TCI specification](https://github.com/ExpertSDR3/TCI/blob/main/TCI%20Protocol.pdf)

## Regression coverage

`js8pro-aether-emulator-tests` runs finite tests and exits:

1. A three-second reference-layout tone at 1824 Hz, measured after filtering and
   quantization by an independent sine/DC least-squares fit.
2. Deliberately permuted native packet blocks, which must fail the quality
   threshold. The frequency is intentionally not phase-periodic over 128 samples;
   a 1500 Hz tone would conceal a permutation of whole identical packets.
3. Mono-float silence interpreted as half duration, versus reference-layout
   silence preserving the full source frame count.
4. The actual Pro TciClient transmitting silent PCM through the independent
   WebSocket server, with native frame counts checked against its clock budget.
5. The actual RadioEngine TUNE path at 1824 Hz and −2 dBFS, software HALT and
   mock PTT release, then fitted native-tone quality and clipping checks.
6. Two real JS8 modem frames, compared sample-for-sample after the server's
   channel interpretation, plus duration and clipping checks.

`--model-only` runs the reference and negative controls without sockets.
`--tune-only` runs those controls plus the actual Pro TUNE path against the mock.
No option points at an external server or a radio. Use Pro's
[`offline-macos.sb`](../offline-macos.sb) for full network test containment.
