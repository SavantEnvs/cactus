// Minimal tokenizer-only model bundle for cactus_init (cactus-engine/src/model.cpp Model::init):
// config.txt -> components/manifest.json -> setup_tokenizer (vocab.txt, merges.txt,
// tokenizer_config.txt, special_tokens.json, chat_template.jinja2). A manifest whose only component is
// "text_embedding" makes Model::init return after the tokenizer is set up, without loading any graph
// or weights (model.cpp: `is_text_embedding` branch), so no real model is needed.
#pragma once
#include "cactus_engine.h"
#include "fuzz_common.h"
#include <dirent.h>
#include <fcntl.h>
#include <string>
#include <vector>

// Bundle files, in the order a fuzz_bundle input lists them (NUL-separated).
static const char* const kBundleFiles[] = {
    "config.txt", "components/manifest.json", "tokenizer_config.txt", "vocab.txt",
    "merges.txt", "special_tokens.json", "chat_template.jinja2",
};
static const size_t kNumBundleFiles = sizeof(kBundleFiles) / sizeof(kBundleFiles[0]);

static inline bool bundle_write_file(const std::string& p, const std::string& s) {
    int fd = open(p.c_str(), O_CREAT | O_TRUNC | O_WRONLY, 0600);
    if (fd < 0) return false;
    bool ok = fuzz_write_all(fd, reinterpret_cast<const uint8_t*>(s.data()), s.size());
    close(fd);
    return ok;
}

// Creates a fresh temp dir holding the given file contents (one per kBundleFiles entry; a missing
// entry means the file is absent). Returns the dir, or "" on failure.
static inline std::string bundle_create(const std::vector<std::string>& files) {
    std::string dir = fuzz_tmpdir() + "/cactus_bundle_XXXXXX";
    if (!mkdtemp(&dir[0])) return "";
    mkdir((dir + "/components").c_str(), 0700);
    for (size_t i = 0; i < files.size() && i < kNumBundleFiles; i++)
        bundle_write_file(dir + "/" + kBundleFiles[i], files[i]);
    return dir;
}

static inline void bundle_remove(const std::string& dir) {
    for (size_t i = 0; i < kNumBundleFiles; i++) unlink((dir + "/" + kBundleFiles[i]).c_str());
    rmdir((dir + "/components").c_str());
    rmdir(dir.c_str());
}

// A tiny byte-level BPE vocabulary: the chat special tokens, then printable ASCII, then a few merges.
static inline std::string bundle_vocab() {
    std::string v = "<unk>\n<s>\n</s>\n<|im_start|>\n<|im_end|>\n<start_of_turn>\n<end_of_turn>\n"
                    "<|startoftext|>\n<|endoftext|>\n<bos>\n<eos>\n<pad>\n";
    for (int c = 0x21; c < 0x7f; c++) { v += (char)c; v += '\n'; }
    v += "\xc4\xa0\n\xe2\x96\x81\n\xc4\x8a\nhe\nll\nllo\nhello\n\xc4\xa0w\nor\nld\nworld\nus\nuser\n";
    return v;
}

static inline std::vector<std::string> bundle_fixture(const char* model_type, const char* tokenizer_cfg) {
    return {
        std::string("model_type=") + model_type + "\nvocab_size=120\nbos_token_id=1\neos_token_id=2\n" +
            (std::string(model_type) == "gemma4"  // Config::from_json requires these for Gemma4
                 ? "hidden_size_per_layer_input=256\nnum_kv_shared_layers=0\nsliding_window=512\n"
                   "global_head_dim=64\nrope_local_base_freq=10000\nfinal_logit_softcapping=30\n"
                   "global_partial_rotary_factor=1\nlayer_types=sliding_attention,full_attention\n"
                 : ""),
        std::string("{\"family\":\"") + model_type + "\",\"components\":[{\"component\":\"text_embedding\"}]}\n",
        tokenizer_cfg,
        bundle_vocab(),
        "h e\nl l\nll o\nhe llo\n\xc4\xa0 w\no r\nl d\nor ld\nw orld\nu s\nus e\nuse r\n",
        "{\"special_tokens\": {\n\"3\": \"<|im_start|>\",\n\"4\": \"<|im_end|>\",\n\"5\": \"<start_of_turn>\",\n"
        "\"6\": \"<end_of_turn>\"\n}}\n",
        "{% for m in messages %}<|im_start|>{{ m.role }}\n{{ m.content }}<|im_end|>\n{% endfor %}",
    };
}

static const char kBpeTokCfg[] =
    "tokenizer_type=bpe\nvocab_format=line_token\nnormalizer=byte_level\ndecoder=byte_level\n"
    "eos_token_id=2\nbos_token_id=1\nunk_token_id=0\nhas_chat_template=true\n";
static const char kSpTokCfg[] =
    "tokenizer_type=sentencepiece\nvocab_format=line_token\nnormalizer=metaspace\n"
    "decoder=replace_metaspace\nbyte_fallback=true\neos_token_id=2\nbos_token_id=1\nunk_token_id=0\n";

// cactus_init starts the engine's telemetry client, which appends an event per init to log files in
// its cache dir and re-reads them on the next init (cloud upload is off: CACTUS_NO_CLOUD_TELE). Point
// that cache at a scratch dir under $TMPDIR (not $HOME) once; harnesses that init per input empty it
// after each input (telemetry_reset) so no state carries over from one input to the next.
static std::string g_telemetry_dir;
static inline void telemetry_setup() {
    setenv("CACTUS_NO_CLOUD_TELE", "1", 1);
    g_telemetry_dir = fuzz_tmpdir() + "/cactus_telemetry_XXXXXX";
    if (!mkdtemp(&g_telemetry_dir[0])) abort();
    cactus_set_telemetry_environment(nullptr, g_telemetry_dir.c_str(), nullptr);
}
static inline void telemetry_reset() {
    cactus_telemetry_shutdown();  // flushes and stops the dispatcher; the next cactus_init restarts it
    if (DIR* d = opendir(g_telemetry_dir.c_str())) {
        while (struct dirent* e = readdir(d))
            if (e->d_name[0] != '.') unlink((g_telemetry_dir + "/" + e->d_name).c_str());
        closedir(d);
    }
}
