// render_compare <golden.png> <actual.png> [diff.png] [--tolerance N] [--max-bad F]
//
// Compares two captures. A pixel is "bad" when any channel differs by more than the
// tolerance (default 8 of 255, which absorbs driver rounding). The images match when
// the bad fraction is at most --max-bad (default 0.002 = 0.2%). Writes a diff image
// (bad pixels red over a dimmed copy of the golden) and prints a one-line summary.
// Exit code: 0 match, 1 mismatch, 2 usage or I/O error.
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image.h>
#include <stb_image_write.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    std::vector<std::string> pos;
    int tolerance = 8;
    double maxBad = 0.002;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--tolerance") && i + 1 < argc) tolerance = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--max-bad") && i + 1 < argc) maxBad = std::atof(argv[++i]);
        else pos.emplace_back(argv[i]);
    }
    if (pos.size() < 2) {
        std::fprintf(stderr, "usage: render_compare golden.png actual.png [diff.png] [--tolerance N] [--max-bad F]\n");
        return 2;
    }
    int gw = 0, gh = 0, aw = 0, ah = 0, n = 0;
    unsigned char* g = stbi_load(pos[0].c_str(), &gw, &gh, &n, 4);
    unsigned char* a = stbi_load(pos[1].c_str(), &aw, &ah, &n, 4);
    if (!g || !a) {
        std::fprintf(stderr, "render_compare: cannot read %s\n", !g ? pos[0].c_str() : pos[1].c_str());
        return 2;
    }
    if (gw != aw || gh != ah) {
        std::printf("size mismatch: golden %dx%d, actual %dx%d\n", gw, gh, aw, ah);
        return 1;
    }
    const size_t count = static_cast<size_t>(gw) * static_cast<size_t>(gh);
    std::vector<unsigned char> diff(count * 4);
    size_t bad = 0;
    int worst = 0;
    double sumSq = 0.0;
    for (size_t p = 0; p < count; ++p) {
        int d = 0;
        for (int c = 0; c < 3; ++c) {
            int e = std::abs(int(g[p * 4 + c]) - int(a[p * 4 + c]));
            d = std::max(d, e);
            sumSq += double(e) * e;
        }
        worst = std::max(worst, d);
        bool isBad = d > tolerance;
        bad += isBad;
        for (int c = 0; c < 3; ++c) diff[p * 4 + c] = static_cast<unsigned char>(g[p * 4 + c] / 4);
        if (isBad) {
            diff[p * 4 + 0] = 255;
            diff[p * 4 + 1] = 0;
            diff[p * 4 + 2] = 0;
        }
        diff[p * 4 + 3] = 255;
    }
    const double fraction = double(bad) / double(count);
    const double rmse = std::sqrt(sumSq / double(count * 3));
    const bool match = fraction <= maxBad;
    std::printf("%s: %zu of %zu pixels over tolerance %d (%.4f%%, limit %.4f%%), worst channel diff %d, RMSE %.3f\n",
                match ? "match" : "MISMATCH", bad, count, tolerance, fraction * 100.0, maxBad * 100.0, worst, rmse);
    if (pos.size() >= 3) stbi_write_png(pos[2].c_str(), gw, gh, 4, diff.data(), gw * 4);
    stbi_image_free(g);
    stbi_image_free(a);
    return match ? 0 : 1;
}
