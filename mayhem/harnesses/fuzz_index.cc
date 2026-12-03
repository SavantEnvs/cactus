// Fuzzes the on-disk vector index (cactus-engine/src/index.cpp) through the public FFI.
// Input layout: byte 0 = embedding dim (1..16), bytes 1..4 = length L of index.bin (LE),
// then L bytes of index.bin, the rest is data.bin. Both files go into a fresh temp dir that
// cactus_index_init(dir, dim) maps and validates; on success the index is read (get/query),
// then mutated (add/delete/compact) as an application would.
#include "cactus_engine.h"
#include "fuzz_common.h"
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <vector>

static bool write_file(const std::string& p, const uint8_t* d, size_t n) {
    int fd = open(p.c_str(), O_CREAT | O_TRUNC | O_WRONLY, 0600);
    if (fd < 0) return false;
    bool ok = fuzz_write_all(fd, d, n);
    close(fd);
    return ok;
}

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    setenv("CACTUS_NO_CLOUD_TELE", "1", 1);
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 5) return -1;
    size_t dim = (data[0] % 16) + 1;
    uint32_t len;
    memcpy(&len, data + 1, 4);
    data += 5; size -= 5;
    if (len > size) len = (uint32_t)size;

    std::string dir = fuzz_tmpdir() + "/cactus_index_XXXXXX";
    if (!mkdtemp(&dir[0])) return 0;
    std::string ip = dir + "/index.bin", dp = dir + "/data.bin";
    if (write_file(ip, data, len) && write_file(dp, data + len, size - len)) {
        cactus_index_t idx = cactus_index_init(dir.c_str(), dim);
        if (idx) {
            int ids[4] = {0, 1, 2, 3};
            std::vector<std::vector<char>> docs(4, std::vector<char>(256)), metas(4, std::vector<char>(256));
            std::vector<std::vector<float>> embs(4, std::vector<float>(dim));
            char* doc_bufs[4]; char* meta_bufs[4]; float* emb_bufs[4];
            size_t doc_sz[4], meta_sz[4], emb_sz[4];
            for (int i = 0; i < 4; i++) {
                doc_bufs[i] = docs[i].data(); doc_sz[i] = docs[i].size();
                meta_bufs[i] = metas[i].data(); meta_sz[i] = metas[i].size();
                emb_bufs[i] = embs[i].data(); emb_sz[i] = embs[i].size();
            }
            cactus_index_get(idx, ids, 4, doc_bufs, doc_sz, meta_bufs, meta_sz, emb_bufs, emb_sz);

            std::vector<float> q(dim, 0.5f);
            const float* qs[1] = {q.data()};
            int out_ids[4]; float out_scores[4];
            int* id_bufs[1] = {out_ids}; float* score_bufs[1] = {out_scores};
            size_t id_sz[1] = {4}, score_sz[1] = {4};
            cactus_index_query(idx, qs, 1, dim, "{\"top_k\":4}", id_bufs, id_sz, score_bufs, score_sz);

            int new_id[1] = {1000};
            const char* new_doc[1] = {"fuzz document"};
            const float* new_emb[1] = {q.data()};
            cactus_index_add(idx, new_id, new_doc, nullptr, new_emb, 1, dim);
            cactus_index_delete(idx, ids, 2);
            cactus_index_compact(idx);
            cactus_index_destroy(idx);
        }
    }
    // Remove everything in the dir, including the index.bin.tmp / data.bin.tmp that compact() leaves
    // behind when it fails part-way, so no temp dirs pile up across inputs.
    if (DIR* d = opendir(dir.c_str())) {
        while (struct dirent* e = readdir(d))
            if (e->d_name[0] != '.' || (e->d_name[1] && (e->d_name[1] != '.' || e->d_name[2])))
                unlink((dir + "/" + e->d_name).c_str());
        closedir(d);
    }
    rmdir(dir.c_str());
    return 0;
}
