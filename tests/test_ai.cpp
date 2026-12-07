#include <gtest/gtest.h>
#include "controller/BattleshipAI.hpp"
#include "model/Board.hpp"
#include <optional>
#include <set>

TEST(AITest, ShootEveryCellOfLargeEmptyBoardOnce){
    const int n = 12;
    BattleshipAI ai(12);
    std::set<std::pair<int, int>> shot;

    for (int i = 0; i < n * n; ++i) {
        Coordinate c = ai.getNextShot();

        ASSERT_GE(c.x, 0);
        ASSERT_GE(c.y, 0);
        ASSERT_LT(c.x, n);
        ASSERT_LT(c.y, n);

        // Always hit a new cell that was not in the set
        ASSERT_TRUE(shot.insert({c.x, c.y}).second);

        ai.recordShotResult(c, AttackResult::Miss, std::nullopt);
    }

    EXPECT_EQ(shot.size(), static_cast<size_t>(n * n));
}