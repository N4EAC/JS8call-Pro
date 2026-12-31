# Pro TCI audio transport

Pro generates real mono float PCM at 48 kHz for both JS8 and TUNE. It requests
`audio_stream_channels:1` for receive. Generic-server TX explicitly declares one
channel. After `device:AetherSDR`, TX uses equal left/right float samples with an
explicit two-channel header. This matches the established WSJT-X audio layout
that the saved Aether TX reader recognizes. It is a compatibility representation
of real audio, not an I/Q modulator.

Each valid TX_CHRONO produces one immediate TX_AUDIO_STREAM response, with no
packet subdivision or extra client-side pacing timer. TCI 2.1
defines `length` as a scalar sample count; the requested duration is
`length / channels / sample_rate`. A two-channel clock with length 2048 at 48 kHz
therefore gets 1024 mono frames (21.333 ms): generic reply length 1024/channels 1,
or Aether-compatible reply length 2048/channels 2 with equal L/R. A mono clock of
512 frames retains its 10.667 ms duration in either representation. Unused
trailing data from the WSJT-X buffer allocation is not sent.

The 0.21.4 unconditional mono policy was insufficient for Aether compatibility.
The saved reference server ignores the TX channel field when detecting equal
float pairs; mono float silence is interpreted at half its intended duration.
The independent emulator reproduces that failure and the full-duration result
of the compatible layout. The receiver-stream description of complex audio in
the specification did not establish this server's TX interpretation. This fixes
a demonstrated compatibility issue; it does not prove the full RF rasp is fixed.

Reserved header words are copied opaquely, including zero values. They are not
standardized sequence counters. The strict mock uses one reserved word as a test
tag only; it rejects duplicate, unsolicited and subdivided replies and separately
exercises an all-zero reserved header.

`TciWriteQueue` serializes WebSocket writes. Controls keep FIFO order and overtake
unsent audio; a reserved queue allowance admits cleanup controls when the audio
queue is full. Cancellation discards unsent audio from older transmission epochs.
It retains the active write's shared buffer until Beast completes it. Already
submitted bytes cannot be recalled. Starting a new transmission invalidates old
pending audio without resetting the active WebSocket operation. PTT OFF also
invalidates unsent audio before its control command is queued.

Diagnostics distinguish source frames accepted (`queued`), copied into responses
(`packetized`) and completed by the local WebSocket writer (`sent`). They also
include pending data writes, completed packets, maximum queue depth, maximum
clock/write gaps, elapsed times, effective frame rates and maximum request-to-write-completion time. Peak and RMS refer
to source samples in completed writes. Drain waits for the source queue and
current-epoch source-bearing writes, followed by the existing 25 ms grace period.
These are local delivery measurements, not remote playout or RF acknowledgments.

Offline coverage includes exact 1500 Hz PCM, mono/two-channel clock headers,
USB/DIGU, generic/AetherSDR identities, four-request bursts, zero reserved words,
malformed clocks, source underrun, cancellation/restart, failed PTT acknowledgments
and the complete mock decode/AUTO-reply/modem/audio pipeline. Queue tests exercise
control priority under a full audio backlog, one active writer, active buffer
lifetime, cancellation and epoch replacement without wall-clock timing assumptions.

[`tests/tci_emulator`](../tests/tci_emulator/README.md) adds an independent
loopback-only Aether-compatible audio interpreter, approximate continuous
48→24 kHz filtering, native 128-sample packetization, a WSJT-X wire-layout adapter
and deliberate packet-order corruption controls. It exercises real Pro TUNE
generation and JS8 PCM through a separate server implementation. It does not
launch AetherSDR, model its complete runtime or reproduce a physical radio/WAN.

On macOS, `tests/offline-macos.sb` contains regression execution to loopback,
denies outbound connections to ports 60000/40001 and denies writes to
`/Applications` and `/Library/Audio`. Regression binaries use temporary data and
mock endpoints, not saved user radio settings. Build test targets without running
the app, packaging, installation or any other application's build targets.

References:

- [Expert Electronics TCI specification, audio streams and parameters (pages 9–10, 35)](https://github.com/ExpertSDR3/TCI/blob/main/TCI%20Protocol.pdf)
- [WSJT-X independent TCI implementation, onBinaryReceived](https://github.com/WSJTX/wsjtx/blob/master/Transceiver/TCITransceiver.cpp#L827)
