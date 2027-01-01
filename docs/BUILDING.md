# Building JS8call Pro

Requires CMake 3.27+, Ninja or another CMake generator, C++20, wxWidgets 3.2+ (core/base), Boost 1.77+, FFTW3f, PortAudio, libsndfile, SQLite3, Hamlib 4.7+, pkg-config, Qt 6.4+ Core/Network and Python 3 for differential tests. macOS also requires the Apple command-line tools/SDK; AVFoundation/Foundation support microphone authorization without involving the Qt GUI.

Example dependencies with Homebrew (review the packages for your system):

```sh
brew install cmake ninja wxwidgets boost fftw portaudio libsndfile sqlite hamlib pkgconf qtbase
cmake -S pro -B pro/build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="$(brew --prefix qtbase)"
cmake --build pro/build --parallel 4
ctest --test-dir pro/build --output-on-failure
```

The tests are offline and use recorded/synthetic audio and mock rigs/local emulator sockets. Do not start an ordinary application profile merely to run regressions. A raw macOS development bundle links installed dependencies. Create a separate portable staging copy with:

```sh
python3 pro/packaging/macos_bundle.py pro/build/js8call-pro.app 'pro/dist/JS8call Pro.app'
```

The destination must not exist. Packaging copies local non-system dependencies, rewrites loader paths, collects notices/source recipes and applies an ad-hoc signature; it does not supply Developer ID signing or notarization. Do not claim older OS compatibility based only on a deployment-target flag: bundled dependencies can require a newer OS.

The Linux/Windows build paths and Windows OmniRig support are source-level integrations and have not been validated for this beta. Omit the Homebrew prefix on those systems and supply appropriate development packages/toolchains.

BETA 1 revision `v0.21.5-beta.1.3` uses the optimized Release configuration. SpotClient destruction is defined out of line, where its private implementation and template definitions are available; the earlier optimized-link failure is resolved. Debug remains supported.
