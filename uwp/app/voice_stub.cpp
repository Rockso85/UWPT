// Voice prompts use whisper.cpp, which is not built for the UWP package yet.
// This stand-in keeps the game quiet instead: Init fails, the state reports Failed with
// Failure::Files, and nothing is ever transcribed. The engine then falls back to its
// recorded prompts and the game still starts.
#include "engine/voice/voice_recognizer.h"

namespace pt::xbox {
// Diagnostic for engine_entry: what main() will see from the voice probe.
int PT_UWP_ProbeCheck(int argc, char** argv) { return pt::VoiceCpuProbe(argc, argv); }
}  // namespace pt::xbox

namespace pt {

// main() reads a non-negative answer as "this run was the voice CPU probe": -1 means no.
int VoiceCpuProbe(int, char**) { return -1; }

VoiceRecognizer::VoiceRecognizer() = default;
VoiceRecognizer::~VoiceRecognizer() = default;

bool VoiceRecognizer::Init(const std::filesystem::path&, const std::string& keyword) {
    keyword_ = keyword;
    state_.store(State::Failed);
    failure_.store(Failure::Files);
    return false;
}

void VoiceRecognizer::Shutdown() {
    state_.store(State::Off);
}

void VoiceRecognizer::Reset() {
    std::lock_guard<std::mutex> lock(mutex_);
    input_.clear();
    results_.clear();
    last_hypothesis_.clear();
}

bool VoiceRecognizer::Feed(std::span<const int16_t>) { return false; }

bool VoiceRecognizer::Finish() { return false; }

bool VoiceRecognizer::Drain() { return false; }

std::string VoiceRecognizer::LastHypothesis() const { return {}; }

std::vector<VoiceRecognizer::Result> VoiceRecognizer::TakeResults() { return {}; }

bool VoiceRecognizer::MatchesKeyword(std::string_view, int, int*) { return false; }

}  // namespace pt
