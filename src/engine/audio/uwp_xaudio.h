#pragma once

#if defined(PT_UWP)

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace pt::audio {

// UWP apps cannot use WASAPI (MMDevAPI.dll is not there for an app container), but they can
// use XAudio2, which the console has. This sink plays the game's float mix through it.
class UwpXAudioSink {
public:
    using RenderFunction = std::function<void(float* interleaved, uint32_t frames, uint32_t channels)>;

    UwpXAudioSink();
    ~UwpXAudioSink();
    UwpXAudioSink(const UwpXAudioSink&) = delete;
    UwpXAudioSink& operator=(const UwpXAudioSink&) = delete;

    bool Open(uint32_t sample_rate, uint32_t channels, RenderFunction render);
    void Close();
    uint32_t Channels() const;
    const std::string& DeviceName() const;
    const std::string& Error() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace pt::audio

#endif
