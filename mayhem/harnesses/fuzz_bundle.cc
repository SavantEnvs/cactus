// Fuzzes model-bundle loading through the public FFI: cactus_init(dir) parses config.txt
// (Config::from_json), components/manifest.json (Model::load_manifest, picojson) and the tokenizer
// files (setup_tokenizer: BPE/SentencePiece vocab + merges, tokenizer_config.txt,
// special_tokens.json, chat_template.jinja2), then the loaded tokenizer is used once
// (cactus_tokenize, cactus_render_prompt) and the handle destroyed.
// Input layout: the bundle files in kBundleFiles order, separated by NUL bytes (fewer sections =
// the remaining files are absent). Each input gets a fresh temp dir, removed afterwards.
#include "cactus_engine.h"
#include "fuzz_bundle.h"
#include <cstring>

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    telemetry_setup();
    cactus_log_set_level(4);  // errors are expected on most inputs; keep the log quiet (set once)
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    std::vector<std::string> files(1);
    for (size_t i = 0; i < size; i++) {
        if (data[i] == 0 && files.size() < kNumBundleFiles) files.emplace_back();
        else files.back() += (char)data[i];
    }
    std::string dir = bundle_create(files);
    if (dir.empty()) return 0;
    cactus_model_t m = cactus_init(dir.c_str(), nullptr, false);
    if (m) {
        uint32_t toks[256];
        size_t n = 0;
        cactus_tokenize(m, "hello world <|im_start|>user", toks, 256, &n);
        static char prompt[1 << 16];
        cactus_render_prompt(m, "[{\"role\":\"system\",\"content\":\"hi\"},{\"role\":\"user\",\"content\":\"hello world\"}]",
                             nullptr, nullptr, prompt, sizeof(prompt));
        cactus_destroy(m);
    }
    bundle_remove(dir);
    telemetry_reset();
    return 0;
}
