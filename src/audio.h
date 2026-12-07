#pragma once
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#include <atomic>
#include <cmath>
#include <string>
#include <vector>
#include <algorithm>

struct AudioDeviceEntry {
    std::string name;
    ma_device_id id{};
    bool isDefault = false;
};

class AudioCapture {
public:
    AudioCapture() = default;
    ~AudioCapture() { Shutdown(); }

    bool Init() {
        ma_backend backends[] = { ma_backend_wasapi };
        if (ma_context_init(backends, 1, nullptr, &m_context) != MA_SUCCESS) {
            if (ma_context_init(nullptr, 0, nullptr, &m_context) != MA_SUCCESS) {
                return false;
            }
        }
        m_contextInitialized = true;
        RefreshDevices();
        return true;
    }

    void Shutdown() {
        StopCapture();
        if (m_contextInitialized) {
            ma_context_uninit(&m_context);
            m_contextInitialized = false;
        }
    }

    void RefreshDevices() {
        m_devices.clear();
        if (!m_contextInitialized) return;

        ma_device_info* pCaptureInfos = nullptr;
        ma_uint32 captureCount = 0;
        if (ma_context_get_devices(&m_context, nullptr, nullptr, &pCaptureInfos, &captureCount) == MA_SUCCESS) {
            for (ma_uint32 i = 0; i < captureCount; ++i) {
                AudioDeviceEntry entry;
                entry.name = pCaptureInfos[i].name;
                entry.id = pCaptureInfos[i].id;
                entry.isDefault = (pCaptureInfos[i].isDefault != 0);
                m_devices.push_back(entry);
            }
        }
    }

    const std::vector<AudioDeviceEntry>& GetDevices() const { return m_devices; }

    bool StartCapture(const std::string& deviceName) {
        StopCapture();
        if (!m_contextInitialized) return false;

        ma_device_config config = ma_device_config_init(ma_device_type_capture);
        config.capture.format = ma_format_f32;
        config.capture.channels = 1;
        config.sampleRate = 48000;
        config.periodSizeInMilliseconds = 16; // ~60Hz low-latency lightweight buffer
        config.dataCallback = DataCallback;
        config.pUserData = this;

        if (!deviceName.empty()) {
            for (const auto& dev : m_devices) {
                if (dev.name == deviceName) {
                    config.capture.pDeviceID = const_cast<ma_device_id*>(&dev.id);
                    break;
                }
            }
        }

        if (ma_device_init(&m_context, &config, &m_device) != MA_SUCCESS) {
            return false;
        }
        m_deviceInitialized = true;

        if (ma_device_start(&m_device) != MA_SUCCESS) {
            ma_device_uninit(&m_device);
            m_deviceInitialized = false;
            return false;
        }
        m_currentDeviceName = deviceName;
        return true;
    }

    void StopCapture() {
        if (m_deviceInitialized) {
            ma_device_uninit(&m_device);
            m_deviceInitialized = false;
        }
        m_currentLevel.store(0.0f, std::memory_order_relaxed);
    }

    float GetLevel() const {
        return m_currentLevel.load(std::memory_order_relaxed);
    }

    bool IsActive() const { return m_deviceInitialized; }
    const std::string& GetCurrentDeviceName() const { return m_currentDeviceName; }

private:
    static void DataCallback(ma_device* pDevice, void* pOutput, const void* pInput, ma_uint32 frameCount) {
        (void)pOutput;
        if (!pInput || frameCount == 0) return;

        auto* self = static_cast<AudioCapture*>(pDevice->pUserData);
        const float* samples = static_cast<const float*>(pInput);

        double sumSq = 0.0;
        for (ma_uint32 i = 0; i < frameCount; ++i) {
            double s = static_cast<double>(samples[i]);
            sumSq += s * s;
        }
        float rms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(frameCount)));

        // Smooth decay so UI meter and voice gate stay responsive yet stable
        float prev = self->m_currentLevel.load(std::memory_order_relaxed);
        float smoothed = (rms > prev) ? (prev * 0.25f + rms * 0.75f) : (prev * 0.80f + rms * 0.20f);
        self->m_currentLevel.store(smoothed, std::memory_order_relaxed);
    }

    ma_context m_context{};
    ma_device m_device{};
    bool m_contextInitialized = false;
    bool m_deviceInitialized = false;
    std::vector<AudioDeviceEntry> m_devices;
    std::string m_currentDeviceName;
    std::atomic<float> m_currentLevel{ 0.0f };
};
