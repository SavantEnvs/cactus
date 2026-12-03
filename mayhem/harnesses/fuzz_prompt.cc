// Fuzzes chat-prompt rendering and tokenization through the public FFI: cactus_render_prompt
// (complete.cpp prepare_prompt: parse_inference_options_json, parse_messages_json, parse_tools_json,
// then the tokenizer's per-model chat template in tokenizer.cpp) and cactus_tokenize (BPE /
// SentencePiece encode) on the rendered prompt and on the raw message text.
//
// The model handles are created ONCE, in LLVMFuzzerInitialize, from minimal tokenizer-only bundles
// (fuzz_bundle.h) for each chat-template family the tokenizer distinguishes. Per input they are only
// read: render_prompt / tokenize do not change the handle for these bundles (no RAG corpus, and the
// gemma4 audio counter is only touched when the manifest asks for the gemma4 audio strategy, which
// none of these do), so each input's result depends only on that input.
//
// Input layout: byte 0 selects the bundle; the rest is messages_json, then optionally a NUL and
// tools_json, then optionally a NUL and options_json.
#include "cactus_engine.h"
#include "fuzz_bundle.h"
#include <cstring>

static std::vector<cactus_model_t> g_models;

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    telemetry_setup();  // telemetry only records the inits here; nothing per input
    cactus_log_set_level(4);
    const struct { const char* type; const char* tok; } kinds[] = {
        {"qwen", kBpeTokCfg}, {"lfm2", kBpeTokCfg}, {"gemma", kSpTokCfg}, {"gemma4", kSpTokCfg},
        {"needle", kBpeTokCfg}, {"generic", kBpeTokCfg},  // tokenizer type UNKNOWN: the im_start chat_template.jinja2 path
    };
    for (const auto& k : kinds) {
        std::string dir = bundle_create(bundle_fixture(k.type, k.tok));
        cactus_model_t m = dir.empty() ? nullptr : cactus_init(dir.c_str(), nullptr, false);
        if (!m) { fprintf(stderr, "fuzz_prompt: cactus_init failed for the %s bundle\n", k.type); abort(); }
        g_models.push_back(m);
        bundle_remove(dir);  // everything is loaded into memory by init
    }
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 1) return -1;
    cactus_model_t m = g_models[data[0] % g_models.size()];
    std::string parts[3];
    size_t p = 0;
    for (size_t i = 1; i < size; i++) {
        if (data[i] == 0 && p < 2) p++;
        else parts[p] += (char)data[i];
    }
    static char prompt[1 << 18];
    int n = cactus_render_prompt(m, parts[0].c_str(), p >= 2 ? parts[2].c_str() : nullptr,
                                 p >= 1 ? parts[1].c_str() : nullptr, prompt, sizeof(prompt));
    static uint32_t toks[1 << 16];
    size_t nt = 0;
    if (n > 0) cactus_tokenize(m, prompt, toks, sizeof(toks) / sizeof(toks[0]), &nt);
    cactus_tokenize(m, parts[0].c_str(), toks, sizeof(toks) / sizeof(toks[0]), &nt);
    return 0;
}
