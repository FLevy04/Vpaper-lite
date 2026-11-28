#include "audio.h"

#include <mmsystem.h>
#include <math.h>

namespace vl {

namespace {
const int kBufferCount = 4;

std::wstring ErrorText(MMRESULT mr) {
    wchar_t buf[256] = {0};
    waveInGetErrorTextW(mr, buf, 256);
    return std::wstring(buf);
}
} // namespace

int AudioMonitor::DeviceCount() {
    return (int)waveInGetNumDevs();
}

std::wstring AudioMonitor::DeviceName(int index) {
    if (index < 0 || index >= DeviceCount()) return L"Default input";
    WAVEINCAPSW caps = {};
    if (waveInGetDevCapsW((UINT_PTR)index, &caps, sizeof(caps)) != MMSYSERR_NOERROR)
        return L"Unknown input";
    return caps.szPname;
}

bool AudioMonitor::TryFormat(UINT device, const WAVEFORMATEX& fmt, const wchar_t* label) {
    auto close = [&]() {
        if (hWave_) {
            waveInStop(hWave_);
            waveInReset(hWave_);
            for (WAVEHDR& h : headers_) {
                if (h.dwFlags & WHDR_PREPARED)
                    waveInUnprepareHeader(hWave_, &h, sizeof(h));
            }
            waveInClose(hWave_);
            hWave_ = nullptr;
        }
        headers_.clear();
        buffers_.clear();
    };

    hWave_ = nullptr;
    MMRESULT mr = waveInOpen(&hWave_, device, &fmt, (DWORD_PTR)event_, 0, CALLBACK_EVENT);
    if (mr != MMSYSERR_NOERROR) {
        lastError_ = ErrorText(mr);
        return false;
    }

    // Buffer length, not OpenDelayMs, is the dominant capture latency.
    DWORD bufferBytes = (DWORD)(fmt.nSamplesPerSec * fmt.nBlockAlign * bufferMs_ / 1000);
    bufferBytes = Clampi((int)bufferBytes, 256, 16384) & ~1u; // even = whole 16-bit samples

    buffers_.assign(kBufferCount, std::vector<uint8_t>(bufferBytes));
    headers_.assign(kBufferCount, WAVEHDR{});
    for (int i = 0; i < kBufferCount; ++i) {
        WAVEHDR& h = headers_[i];
        h.lpData = (LPSTR)buffers_[i].data();
        h.dwBufferLength = bufferBytes;
        // Do NOT zero dwFlags after Prepare: that clears WHDR_PREPARED and
        // waveInAddBuffer then rejects the header.
        mr = waveInPrepareHeader(hWave_, &h, sizeof(h));
        if (mr != MMSYSERR_NOERROR) {
            lastError_ = L"Buffer prepare failed: " + ErrorText(mr);
            close();
            return false;
        }
    }

    for (WAVEHDR& h : headers_) {
        h.dwBytesRecorded = 0;
        mr = waveInAddBuffer(hWave_, &h, sizeof(h));
        if (mr != MMSYSERR_NOERROR) {
            lastError_ = L"Buffer queue failed: " + ErrorText(mr);
            close();
            return false;
        }
    }

    mr = waveInStart(hWave_);
    if (mr != MMSYSERR_NOERROR) {
        lastError_ = L"Capture start failed: " + ErrorText(mr);
        close();
        return false;
    }

    formatText_ = label;
    lastError_.clear();
    return true;
}

bool AudioMonitor::Start(int deviceIndex, int bufferMs, std::wstring* error) {
    Stop();
    bufferMs_ = Clampi(bufferMs, 10, 200);
    lastError_.clear();
    formatText_.clear();

    event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!event_) {
        lastError_ = L"Could not create audio event.";
        if (error) *error = lastError_;
        return false;
    }

    UINT device = (deviceIndex < 0) ? (UINT)WAVE_MAPPER : (UINT)deviceIndex;

    // Devices differ in supported formats; 16 kHz mono is not universal.
    struct Candidate { DWORD rate; WORD channels; const wchar_t* label; };
    const Candidate candidates[] = {
        { 16000, 1, L"16 kHz mono" },
        { 48000, 2, L"48 kHz stereo" },
        { 44100, 2, L"44.1 kHz stereo" },
        { 48000, 1, L"48 kHz mono" },
        { 44100, 1, L"44.1 kHz mono" },
        { 8000,  1, L"8 kHz mono" }
    };

    std::wstring firstError;
    for (const Candidate& c : candidates) {
        WAVEFORMATEX fmt = {};
        fmt.wFormatTag = WAVE_FORMAT_PCM;
        fmt.nChannels = c.channels;
        fmt.nSamplesPerSec = c.rate;
        fmt.wBitsPerSample = 16;
        fmt.nBlockAlign = (WORD)(fmt.nChannels * fmt.wBitsPerSample / 8);
        fmt.nAvgBytesPerSec = fmt.nSamplesPerSec * fmt.nBlockAlign;

        if (TryFormat(device, fmt, c.label)) {
            running_.store(true);
            level_.store(0.0f);
            thread_ = std::thread(&AudioMonitor::Thread, this);
            return true;
        }
        if (firstError.empty()) firstError = lastError_;
    }

    lastError_ = L"Microphone open failed: " + firstError;
    if (error) *error = lastError_;
    CloseHandle(event_);
    event_ = nullptr;
    return false;
}

void AudioMonitor::Thread() {
    while (running_.load(std::memory_order_relaxed)) {
        DWORD r = WaitForSingleObject(event_, 250);
        if (r == WAIT_TIMEOUT) continue;
        if (!running_.load(std::memory_order_relaxed)) break;
        if (r != WAIT_OBJECT_0) break;

        for (WAVEHDR& h : headers_) {
            if (!(h.dwFlags & WHDR_DONE)) continue;

            double sum = 0.0;
            const int16_t* s = (const int16_t*)h.lpData;
            const int n = (int)(h.dwBytesRecorded / sizeof(int16_t));
            for (int i = 0; i < n; ++i) {
                double v = (double)s[i] / 32768.0;
                sum += v * v;
            }
            float rms = (n > 0) ? (float)sqrt(sum / n) : 0.0f;
            // 0.12 RMS maps to full scale; speech typically lands around 0.25-0.8.
            level_.store(Clampf(rms / 0.12f, 0.0f, 1.0f), std::memory_order_relaxed);

            h.dwFlags &= ~WHDR_DONE; // keep WHDR_PREPARED
            h.dwBytesRecorded = 0;
            waveInAddBuffer(hWave_, &h, sizeof(h));
        }
    }
}

void AudioMonitor::Stop() {
    running_.store(false);
    if (hWave_) {
        waveInStop(hWave_);
        waveInReset(hWave_);
    }
    if (event_) SetEvent(event_);
    if (thread_.joinable()) thread_.join();

    if (hWave_) {
        for (WAVEHDR& h : headers_) {
            if (h.dwFlags & WHDR_PREPARED)
                waveInUnprepareHeader(hWave_, &h, sizeof(h));
        }
        waveInClose(hWave_);
        hWave_ = nullptr;
    }
    if (event_) {
        CloseHandle(event_);
        event_ = nullptr;
    }
    headers_.clear();
    buffers_.clear();
    level_.store(0.0f);
}

} // namespace vl
