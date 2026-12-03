// Fuzzes the CGRF graph file loader (cactus-graph/src/io.cpp) through the public FFI:
// cactus_graph_load(path) parses the header, node table, shapes and op params and rebuilds the graph.
#include "cactus_graph.h"
#include "fuzz_common.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    std::string path = fuzz_write_temp(data, size, ".cgrf");
    if (path.empty()) return 0;
    cactus_graph_t g = cactus_graph_load(path.c_str());
    if (g) cactus_graph_destroy(g);
    unlink(path.c_str());
    return 0;
}
