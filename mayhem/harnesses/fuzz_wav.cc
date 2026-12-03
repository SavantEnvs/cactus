// Fuzzes the WAV reader and audio front end through the public FFI
// cactus_preprocess_audio_features(path, model_type, mel_bins, ...) (cactus-engine/src/transcribe.cpp):
// load_wav (cactus-kernels/src/wav.h: RIFF/fmt/data chunk walk), resample_to_16k_fp32, then the
// model's spectrogram pipeline. This is the path cactus_transcribe / cactus_audio_embed take for an
// audio file, without needing a model handle.
// Input layout: byte 0 selects the front end (Parakeet or Gemma4, 128 mel bins), the rest is the .wav
// file. The Whisper front end is left out: it pads every input to 30 s of audio
// (pad_or_trim_whisper_waveform) and takes 15-27 s per input under ASan, far past the exec timeout;
// it shares load_wav / resample_to_16k_fp32 with the two front ends kept.
#include "cactus_engine.h"
#include "fuzz_common.h"
#include <vector>

static const struct { const char* model_type; size_t bins; } kFrontEnds[] = {
    {"parakeet", 128}, {"gemma4", 128},
};

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    setenv("CACTUS_NO_CLOUD_TELE", "1", 1);
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 1) return -1;
    const auto& fe = kFrontEnds[data[0] % 2];
    std::string path = fuzz_write_temp(data + 1, size - 1, ".wav");
    if (path.empty()) return 0;
    static std::vector<float> features(4u << 20);  // output buffer only; overwritten per input
    size_t count = 0, bins = 0, frames = 0;
    cactus_preprocess_audio_features(path.c_str(), fe.model_type, fe.bins, features.data(),
                                     features.size() * sizeof(float), &count, &bins, &frames);
    unlink(path.c_str());
    return 0;
}
