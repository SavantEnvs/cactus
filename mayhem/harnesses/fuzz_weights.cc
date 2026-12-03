// Fuzzes the CACT weight/tensor file reader (cactus-graph/src/io.cpp MappedFile header parsing:
// magic, shape, precision, quantization group/scale layout, data offset) through the public FFI:
// cactus_graph_mmap_weights(path) maps the file as a graph node, a scalar op consumes it, and
// cactus_graph_execute reads the mapped tensor. The temp file name is unique per input, so the
// process-wide MappedFileRegistry (weak_ptr cache keyed by filename) never serves an old input.
#include "cactus_graph.h"
#include "fuzz_common.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    std::string path = fuzz_write_temp(data, size, ".weights");
    if (path.empty()) return 0;
    cactus_graph_t g = cactus_graph_create();
    if (g) {
        cactus_node_t w = 0, out = 0;
        if (cactus_graph_mmap_weights(g, path.c_str(), &w) == 0 &&
            cactus_graph_scalar_multiply(g, w, 2.0f, &out) == 0 &&
            cactus_graph_execute(g) == 0) {
            cactus_tensor_info_t info;
            cactus_graph_get_output_info(g, out, &info);
        }
        cactus_graph_destroy(g);
    }
    unlink(path.c_str());
    return 0;
}
