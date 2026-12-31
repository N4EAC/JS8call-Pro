# Reporting and API provenance

Baseline: `js8call/js8call` commit `a7ff1be0b389d287fdc56e2ea0d06962aa68127d`. Original root sources are not modified.

`upstream/PSKReporter.cpp/.hpp`, `SpotClient.cpp/.h` and `APRSISClient.cpp/.h` retain upstream serialization, batching and network protocols. Pro replaces the GUI Configuration dependency with `PskConfiguration.h`, supplies injectable endpoints for local fixtures and reads packaged eclipse dates. SpotClient exposes a flush method and retains its queue until host resolution completes. APRSISClient initializes pause/skip state explicitly. Qt6 Core/Network remain private runtime dependencies; there is no Qt GUI event loop or widget interface.

`Reporting.cpp` owns these objects in a private Qt worker thread and implements native policy gates, queued band-change settling, replay/self/invalid-buffer/blacklist suppression, N1MM ADIF UDP and N3FJP ADDDIRECT/CHECKLOG XML TCP adapters. Those external logger fields follow root `LogQSO.cpp`; payload tests verify fields and escaping against local sinks. Logs remain in Pro's separate profile.

`network/Api.cpp` is a native adapter around root `Message.cpp/.h` and `MessageError.cpp`, which are compiled directly. Dispatcher names, fields, sparse mode IDs, request correlation, successful silent commands, TCP newline framing and UDP messages follow root `mainwindow.cpp`, `TCPServer.*` and `UDPClient.*`. wx main-thread handling provides snapshots and executes accepted mutations. No undocumented MAIN.* commands or waterfall/PCM JSON events were invented. Default transports/request acceptance are off.

`core/upstream/Geodesic.*` preserve root geodesic calculations. The accompanying Maidenhead header omits its Qt GUI validator wrapper, retaining the parsing/data needed by those calculations. `core/Frequency.cpp` derives its RF-to-ADIF band bounds from root `Bands.cpp`. All root `.pal` resources and `eclipse.txt` are packaged without changes. Display flattening compiles root `Flatten.cpp` directly.

Tests contact loopback mock endpoints only. Internet reporting and physical radio interoperability remain separate acceptance work. See [current status](../../docs/js8call-pro/PARITY.md), root COPYING and retained source notices.

BETA 1 optimized-build correction defines SpotClient destruction out of line after its private implementation. This ensures pimpl destruction is instantiated in the correct translation unit under optimization; reporting serialization and network behavior are unchanged. ReportingTests checks QObject-owner cleanup of both the client and implementation without starting networking for that lifetime fixture.
