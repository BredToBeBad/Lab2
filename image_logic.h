#pragma once
#include <algorithm>
#include <cstdint>
#include <unordered_map>
#include <vector>

using Pixel = std::uint32_t; // 0x00RRGGBB, bytes in memory: B G R 0

struct Image {
    int w = 0, h = 0;
    std::vector<Pixel> pixels;
    std::vector<unsigned char> outside;
    Pixel fill = 0;
    int recolor = -1;

    // Detect background from the top-left pixel, then flood-fill from all edges.
    // Only edge-connected background is removed; enclosed lettering is preserved.
    void analyze() {
        const Pixel bg = pixels.front();
        outside.assign(pixels.size(), 0);
        std::vector<int> queue;
        auto add = [&](int x, int y) {
            int i = y * w + x;
            if (!outside[i] && pixels[i] == bg) {
                outside[i] = 1;
                queue.push_back(i);
            }
        };
        for (int x = 0; x < w; ++x) { add(x, 0); add(x, h - 1); }
        for (int y = 0; y < h; ++y) { add(0, y); add(w - 1, y); }
        for (size_t j = 0; j < queue.size(); ++j) {
            int i = queue[j], x = i % w, y = i / w;
            if (x > 0) add(x - 1, y);
            if (x + 1 < w) add(x + 1, y);
            if (y > 0) add(x, y - 1);
            if (y + 1 < h) add(x, y + 1);
        }
        // Determine the dominant foreground color for the optional recolor.
        std::unordered_map<Pixel, size_t> counts;
        size_t best = 0;
        for (size_t i = 0; i < pixels.size(); ++i) {
            if (!outside[i] && pixels[i] != bg) {
                size_t n = ++counts[pixels[i]];
                if (n > best) { best = n; fill = pixels[i]; }
            }
        }
        recolor = -1;
    }

    std::vector<Pixel> compose(Pixel windowColor) const {
        const Pixel colors[] = {0xE53935, 0x1565C0, 0x8E24AA, 0xEF6C00, 0x008000};
        auto result = pixels;
        for (size_t i = 0; i < result.size(); ++i) {
            if (outside[i]) result[i] = windowColor;
            else if (recolor >= 0 && result[i] == fill) result[i] = colors[recolor];
        }
        return result;
    }
};
