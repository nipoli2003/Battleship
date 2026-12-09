/**
 * @file IslandGenerator.hpp
 * @brief Header-only island layout generator (no dependencies besides the STL).
 *
 * Meant to run ONCE per match on the server (or in the local bot match). The
 * resulting mask is shared by both boards and sent to both clients.
 *
 * Guarantees for every generated layout:
 *   - islands are small blobs (1-4 cells) that do not touch each other (8-neighbourhood),
 *   - all water cells stay 4-connected (no sealed-off lakes),
 *   - at least one row and one column keep an uninterrupted water run of
 *     `minOpenRun` cells, so the largest ship can still be placed in both orientations.
 *
 * You should still verify that your real fleet fits (e.g. try Board::generateRandomFleet
 * on the finished mask and regenerate on failure).
 */
#pragma once

#include <algorithm>
#include <cmath>
#include <random>
#include <utility>
#include <vector>

namespace battleship {

/// @return w*h mask, index = y*w + x, 1 = island, 0 = water.
inline std::vector<int> generateIslands(int w, int h, std::mt19937& rng,
                                        double density = 0.10, int minOpenRun = 5) {
    std::vector<int> g(static_cast<size_t>(w) * h, 0);
    const int target = std::max(2, static_cast<int>(std::lround(w * h * density)));
    auto idx = [&](int x, int y) { return static_cast<size_t>(y) * w + x; };
    auto inb = [&](int x, int y) { return x >= 0 && y >= 0 && x < w && y < h; };

    auto waterConnected = [&](const std::vector<int>& m) {
        int total = 0, sx = -1, sy = -1;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                if (!m[idx(x, y)]) {
                    ++total;
                    if (sx < 0) { sx = x; sy = y; }
                }
        if (total == 0) return false;
        std::vector<char> seen(m.size(), 0);
        std::vector<std::pair<int, int>> st{{sx, sy}};
        seen[idx(sx, sy)] = 1;
        int count = 0;
        while (!st.empty()) {
            auto [x, y] = st.back();
            st.pop_back();
            ++count;
            const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
            for (int k = 0; k < 4; ++k) {
                int nx = x + dx[k], ny = y + dy[k];
                if (inb(nx, ny) && !m[idx(nx, ny)] && !seen[idx(nx, ny)]) {
                    seen[idx(nx, ny)] = 1;
                    st.push_back({nx, ny});
                }
            }
        }
        return count == total;
    };

    auto hasOpenRuns = [&](const std::vector<int>& m) {
        bool rowOk = false, colOk = false;
        for (int y = 0; y < h && !rowOk; ++y) {
            int run = 0;
            for (int x = 0; x < w; ++x) {
                run = m[idx(x, y)] ? 0 : run + 1;
                if (run >= minOpenRun) { rowOk = true; break; }
            }
        }
        for (int x = 0; x < w && !colOk; ++x) {
            int run = 0;
            for (int y = 0; y < h; ++y) {
                run = m[idx(x, y)] ? 0 : run + 1;
                if (run >= minOpenRun) { colOk = true; break; }
            }
        }
        return rowOk && colOk;
    };

    int placed = 0;
    for (int guard = 0; placed < target && guard < 4000; ++guard) {
        const int want = std::min(target - placed, 1 + static_cast<int>(rng() % 4));
        std::vector<std::pair<int, int>> blob{{static_cast<int>(rng() % w), static_cast<int>(rng() % h)}};

        auto inBlob = [&](int x, int y) {
            return std::any_of(blob.begin(), blob.end(), [&](auto& p) { return p.first == x && p.second == y; });
        };
        for (int tries = 0; static_cast<int>(blob.size()) < want && tries < 24; ++tries) {
            auto [bx, by] = blob[rng() % blob.size()];
            const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
            int k = static_cast<int>(rng() % 4);
            int nx = bx + dx[k], ny = by + dy[k];
            if (inb(nx, ny) && !inBlob(nx, ny)) blob.push_back({nx, ny});
        }

        // must not overlap / touch (8-neighbourhood) another island
        bool ok = true;
        for (auto [x, y] : blob) {
            for (int oy = -1; oy <= 1 && ok; ++oy)
                for (int ox = -1; ox <= 1 && ok; ++ox) {
                    int nx = x + ox, ny = y + oy;
                    if (inb(nx, ny) && g[idx(nx, ny)] && !inBlob(nx, ny)) ok = false;
                }
            if (!ok) break;
        }
        if (!ok) continue;

        std::vector<int> trial = g;
        for (auto [x, y] : blob) trial[idx(x, y)] = 1;
        if (!waterConnected(trial) || !hasOpenRuns(trial)) continue;

        g = std::move(trial);
        placed += static_cast<int>(blob.size());
    }
    return g;
}

} // namespace battleship