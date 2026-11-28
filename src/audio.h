#pragma once
#include "common.h"
#include <mmsystem.h>
#include <atomic>
#include <thread>

namespace vl {

// Lightweight microphone level meter built on the legacy waveIn API.
// Negotiates several common PCM formats because many headsets reject 16 kHz.
class AudioMonitor {
public:
    AudioMonitor() = default;
    ~AudioMonitor() { Stop(); }

    bool Start(int deviceIndex, int bufferMs, std::wstring* error);
    void Stop();

    float Level() const { return level_.load(std::memory_order_relaxed); }
    bool IsRunning() const { return running_.load(std::memory_order_relaxed); }
    const std::wstring& LastError() const { return lastError_; }
    const std::wstring& ActiveFormat() const { return formatText_; }

    static int DeviceCount();
    static std::wstring DeviceName(int index);

private:
    bool TryFormat(UINT device, const WAVEFORMATEX& fmt, const wchar_t* label);
    void Thread();

    HWAVEIN hWave_ = nullptr;
    HANDLE event_ = nullptr;
    std::vector<WAVEHDR> headers_;
    std::vector<std::vector<uint8_t>> buffers_;
    std::thread thread_;
    std::atomic<bool> running_{false};
    std::atomic<float> level_{0.0f};
    std::wstring lastError_;
    std::wstring formatText_;
    int bufferMs_ = 40;
};

} // namespace vl
