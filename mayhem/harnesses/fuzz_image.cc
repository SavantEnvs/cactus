// Fuzzes the image decoders behind the public kernels API (cactus-kernels/src/image.cpp over the
// vendored stb_image): cactus_image_info, then cactus_image_load to RGB, then a resize of the
// decoded pixels, as the VLM preprocessing path does.
#include "cactus_kernels.h"
#include "fuzz_common.h"
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    std::string path = fuzz_write_temp(data, size, ".img");
    if (path.empty()) return 0;
    int w = 0, h = 0, c = 0;
    cactus_image_info(path.c_str(), &w, &h, &c);
    unsigned char* px = cactus_image_load(path.c_str(), &w, &h, &c, 3);
    if (px) {
        if (w > 0 && h > 0) {
            std::vector<unsigned char> out(16 * 16 * 3);
            cactus_image_resize_uint8(px, w, h, out.data(), 16, 16, 3);
        }
        cactus_image_free(px);
    }
    unlink(path.c_str());
    return 0;
}
