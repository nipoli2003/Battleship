/**
 * @file AbilityFx.hpp
 * @brief Data + timing for sequential torpedo / bombing-run strike animations.
 *
 * Header-only, no raylib dependency. Shared by:
 *   - ClientState  (holds the last StrikeEvent),
 *   - GraphicalView (plays the strike and delays the reveal of the hit cells),
 *   - the controller / bot logic (AbilityFx::*Duration() tells it how long the other side must wait).
 */
#pragma once

#include <algorithm>
#include <cmath>
#include <deque>
#include <utility>
#include <vector>

namespace AbilityFx {

// ---------------------------------------------------------------- state-side event
/// Filled by the controller whenever the server reports a torpedo or bombing run.
/// It MUST be published in the same ClientState snapshot as the board update it belongs to.
struct StrikeEvent {
    int serial{0};      ///< 0 = none; increase by one for every new strike
    int shooter{-1};    ///< player index of the attacker
    int type{-1};       ///< static_cast<int>(Protocol::AbilityType)
    int orientation{0}; ///< 0 = horizontal (row), 1 = vertical (column)
    std::vector<std::pair<int, int>> cells; ///< every cell the strike affects (x, y), any order
};

// ---------------------------------------------------------------- timing (seconds / cells per second)
constexpr float kTorpedoLaunch = 0.45f; ///< delay before the torpedo starts running
constexpr float kTorpedoSpeed = 7.5f;   ///< cells per second
constexpr float kTorpedoStart = -0.5f;  ///< start position along the lane (cell units, just outside the board)
constexpr float kTorpedoLinger = 0.7f;  ///< time kept after the last impact

constexpr float kBomberLead = 0.30f;    ///< delay before the formation enters
constexpr float kBomberSpeed = 7.5f;    ///< cells per second
constexpr float kBomberStart = -2.5f;   ///< lead jet start position (cell units)
constexpr float kBomberEndPad = 2.0f;   ///< lead jet end position beyond the board end
constexpr float kBombDrop = 0.22f;      ///< fall time of a bomb

/// Total time the other side has to wait for a torpedo whose last affected cell has axis index `lastAxisIndex`.
inline float torpedoDuration(int lastAxisIndex) {
    return kTorpedoLaunch + (lastAxisIndex + 0.5f - kTorpedoStart) / kTorpedoSpeed + kTorpedoLinger;
}
/// Total time for a bombing run across a board line of `boardLen` cells.
inline float bombingDuration(int boardLen) {
    return kBomberLead + (boardLen + kBomberEndPad - kBomberStart) / kBomberSpeed;
}
/// Upper bound for any strike on a board of the given size (handy for bot delays).
inline float maxStrikeDuration(int boardW, int boardH) {
    const int len = std::max(boardW, boardH);
    return std::max(torpedoDuration(len - 1), bombingDuration(len));
}

// ---------------------------------------------------------------- runtime strike (view side)
enum class Kind { Torpedo, Bombing };

struct Strike {
    Kind kind{Kind::Torpedo};
    bool vertical{false};
    bool onEnemyBoard{false};                ///< true: the local player is the attacker
    int serial{0};
    int boardLen{10};                        ///< length of the lane (W for rows, H for columns)
    std::vector<std::pair<int, int>> cells;  ///< sorted ascending along the lane axis
    std::vector<int> before;                 ///< displayed value of each cell BEFORE the strike
    std::vector<float> revealAt;             ///< seconds after start at which each cell is revealed
    float duration{0.0f};
    double startTime{0.0};
    bool started{false};
    int revealed{0};                         ///< how many cells are revealed so far

    [[nodiscard]] int axisOf(size_t i) const { return vertical ? cells[i].second : cells[i].first; }
    [[nodiscard]] int lane() const { return vertical ? cells.front().first : cells.front().second; }
};

/// Builds a strike from an event. `prevBoard` is the target board as it was displayed BEFORE the event
/// (stride = boardW). `emptyValue` is used for cells missing from it.
inline Strike makeStrike(const StrikeEvent& ev, Kind kind, bool onEnemyBoard, int boardW, int boardH,
                         const std::vector<int>& prevBoard, int emptyValue) {
    Strike s;
    s.kind = kind;
    s.vertical = (ev.orientation == 1);
    s.onEnemyBoard = onEnemyBoard;
    s.serial = ev.serial;
    s.boardLen = s.vertical ? boardH : boardW;
    s.cells = ev.cells;
    std::sort(s.cells.begin(), s.cells.end(), [&](auto& a, auto& b) {
        return s.vertical ? (a.second != b.second ? a.second < b.second : a.first < b.first)
                          : (a.first != b.first ? a.first < b.first : a.second < b.second);
    });
    for (auto [x, y] : s.cells) {
        size_t idx = static_cast<size_t>(y) * boardW + x;
        s.before.push_back(idx < prevBoard.size() ? prevBoard[idx] : emptyValue);
    }
    for (size_t i = 0; i < s.cells.size(); ++i) {
        const float center = s.axisOf(i) + 0.5f;
        s.revealAt.push_back(kind == Kind::Torpedo
                                 ? kTorpedoLaunch + (center - kTorpedoStart) / kTorpedoSpeed
                                 : kBomberLead + (center - kBomberStart) / kBomberSpeed);
    }
    const int lastAxis = s.axisOf(s.cells.size() - 1);
    s.duration = kind == Kind::Torpedo ? torpedoDuration(lastAxis) : bombingDuration(s.boardLen);
    (void)boardH;
    return s;
}

/// Starts the strike on first call and reveals every cell whose time has come.
inline void advance(Strike& s, double now) {
    if (!s.started) {
        s.started = true;
        s.startTime = now;
    }
    const double el = now - s.startTime;
    while (s.revealed < static_cast<int>(s.cells.size()) && el >= s.revealAt[s.revealed]) ++s.revealed;
}

inline bool finished(const Strike& s, double now) { return s.started && now - s.startTime >= s.duration; }

/// Hides the not-yet-revealed cells of every queued strike on the given board by restoring their old value.
/// Applied last-to-first so that the EARLIEST strike has the final say if cells overlap.
inline void applyMask(std::vector<int>& board, const std::deque<Strike>& queue, bool enemyBoard, int boardW) {
    for (auto it = queue.rbegin(); it != queue.rend(); ++it) {
        if (it->onEnemyBoard != enemyBoard) continue;
        for (size_t i = static_cast<size_t>(it->revealed); i < it->cells.size(); ++i) {
            size_t idx = static_cast<size_t>(it->cells[i].second) * boardW + it->cells[i].first;
            if (idx < board.size()) board[idx] = it->before[i];
        }
    }
}

} // namespace AbilityFx