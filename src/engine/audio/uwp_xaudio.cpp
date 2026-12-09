#include "engine/audio/uwp_xaudio.h"

#if defined(PT_UWP)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <xaudio2.h>

#include <atomic>
#include <vector>

namespace pt::audio {
namespace {

constexpr uint32_t kFramesPerBuffer = 1024;
constexpr uint32_t kBufferCount = 4;

}  // namespace

struct UwpXAudioSink::Impl : IXAudio2VoiceCallback {
    IXAudio2* engine = nullptr;
    IXAudio2MasteringVoice* master = nullptr;
    IXAudio2SourceVoice* voice = nullptr;
    RenderFunction render;
    std::string error;
    std::string name = "Xbox audio (XAudio2)";
    uint32_t channels = 2;
    std::vector<float> pcm;
    std::vector<XAUDIO2_BUFFER> buffers;
    std::atomic<bool> closing{false};

    ~Impl() { Shutdown(); }

    void STDMETHODCALLTYPE OnVoiceProcessingPassStart(UINT32) override {}
    void STDMETHODCALLTYPE OnVoiceProcessingPassEnd() override {}
    void STDMETHODCALLTYPE OnStreamEnd() override {}
    void STDMETHODCALLTYPE OnBufferStart(void*) override {}
    void STDMETHODCALLTYPE OnLoopEnd(void*) override {}
    void STDMETHODCALLTYPE OnVoiceError(void*, HRESULT) override {}

    void STDMETHODCALLTYPE OnBufferEnd(void* context) override {
        if (closing.load(std::memory_order_relaxed) || !voice) return;
        Submit(static_cast<size_t>(reinterpret_cast<uintptr_t>(context)));
    }

    void Submit(size_t index) {
        float* data = pcm.data() + index * kFramesPerBuffer * channels;
        if (render) render(data, kFramesPerBuffer, channels);
        XAUDIO2_BUFFER& buffer = buffers[index];
        buffer.Flags = 0;
        buffer.AudioBytes = kFramesPerBuffer * channels * static_cast<uint32_t>(sizeof(float));
        buffer.pAudioData = reinterpret_cast<const BYTE*>(data);
        buffer.PlayBegin = 0;
        buffer.PlayLength = 0;
        buffer.LoopBegin = 0;
        buffer.LoopLength = 0;
        buffer.LoopCount = 0;
        buffer.pContext = reinterpret_cast<void*>(index);
        voice->SubmitSourceBuffer(&buffer, nullptr);
    }

    void Shutdown() {
        closing.store(true, std::memory_order_relaxed);
        if (voice) {
            voice->Stop(0);
            voice->FlushSourceBuffers();
            voice->DestroyVoice();
            voice = nullptr;
        }
        if (master) {
            master->DestroyVoice();
            master = nullptr;
        }
        if (engine) {
            engine->Release();
            engine = nullptr;
        }
    }
};

UwpXAudioSink::UwpXAudioSink() = default;
UwpXAudioSink::~UwpXAudioSink() { Close(); }

bool UwpXAudioSink::Open(uint32_t sample_rate, uint32_t channels, RenderFunction render) {
    Close();
    impl_ = std::make_unique<Impl>();
    impl_->channels = channels ? channels : 2;
    impl_->render = std::move(render);

    HRESULT hr = XAudio2Create(&impl_->engine, 0, XAUDIO2_DEFAULT_PROCESSOR);
    if (FAILED(hr)) {
        impl_->error = "XAudio2Create failed";
        impl_.reset();
        return false;
    }
    hr = impl_->engine->CreateMasteringVoice(&impl_->master, impl_->channels, sample_rate);
    if (FAILED(hr)) {
        impl_->error = "the mastering voice could not be made";
        impl_.reset();
        return false;
    }

    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    format.nChannels = static_cast<WORD>(impl_->channels);
    format.nSamplesPerSec = sample_rate;
    format.wBitsPerSample = 32;
    format.nBlockAlign = static_cast<WORD>(impl_->channels * sizeof(float));
    format.nAvgBytesPerSec = sample_rate * format.nBlockAlign;
    format.cbSize = 0;
    hr = impl_->engine->CreateSourceVoice(&impl_->voice, &format, 0, XAUDIO2_MAX_FREQ_RATIO, impl_.get());
    if (FAILED(hr)) {
        impl_->error = "the source voice could not be made";
        impl_.reset();
        return false;
    }
    hr = impl_->voice->Start(0);
    if (FAILED(hr)) {
        impl_->error = "the source voice could not start";
        impl_.reset();
        return false;
    }
    impl_->pcm.assign(static_cast<size_t>(kFramesPerBuffer) * impl_->channels * kBufferCount, 0.0f);
    impl_->buffers.assign(kBufferCount, XAUDIO2_BUFFER{});
    for (size_t i = 0; i < kBufferCount; ++i) impl_->Submit(i);
    return true;
}

void UwpXAudioSink::Close() {
    if (!impl_) return;
    impl_->Shutdown();
    impl_.reset();
}

uint32_t UwpXAudioSink::Channels() const { return impl_ ? impl_->channels : 0; }

const std::string& UwpXAudioSink::DeviceName() const {
    static const std::string empty;
    return impl_ ? impl_->name : empty;
}

const std::string& UwpXAudioSink::Error() const {
    static const std::string empty;
    return impl_ ? impl_->error : empty;
}

}  // namespace pt::audio

#endif
