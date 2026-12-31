// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <portaudio.h>
#include <mutex>
namespace js8pro {
// PortAudio's process-wide initialization count is shared by RX/TX and notifications.
// Serialize changes to it; each successful acquire has one matching release.
inline std::mutex& portAudioLifecycleMutex(){static std::mutex mutex;return mutex;}
inline PaError acquirePortAudio(){std::lock_guard lock(portAudioLifecycleMutex());return Pa_Initialize();}
inline void releasePortAudio(){std::lock_guard lock(portAudioLifecycleMutex());Pa_Terminate();}
}
