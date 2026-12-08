#include <gtest/gtest.h>

#include "controller/BattleshipAI.hpp"

#include <set>
#include <utility>

TEST(AITest, GenerateLegalPlacementHasFiveShips) {
    BattleshipAI ai;
    auto p = ai.generateLegalPlacement();
    EXPECT_EQ(p.size(), standardFleet.size());
}

TEST(AITest, GenerateLegalPlacementFitsOnBoard) {
    BattleshipAI ai;
    auto p = ai.generateLegalPlacement();
    Board scratch;
    for (auto &entry : p) {
        auto &coord = entry.second.first;
        auto &orient = entry.second.second;
        auto ship = std::make_shared<Ship>(entry.first, orient);
        EXPECT_TRUE(scratch.placeShip(ship, coord));
    }
}

TEST(AITest, GetNextShotInBounds) {
    BattleshipAI ai;
    for (int i = 0; i < 20; ++i) {
        Coordinate c = ai.getNextShot();
        EXPECT_GE(c.x, 0);
        EXPECT_LT(c.x, Board::DEFAULT_SIZE);
        EXPECT_GE(c.y, 0);
        EXPECT_LT(c.y, Board::DEFAULT_SIZE);
    }
}

TEST(AITest, AfterHitTargetsAdjacentCell) {
    BattleshipAI ai;
    Coordinate hit{5, 5};
    ai.recordShotResult(hit, AttackResult::Hit, std::nullopt);

    Coordinate next = ai.getNextShot();
    int manhattan = std::abs(next.x - hit.x) + std::abs(next.y - hit.y);
    EXPECT_EQ(manhattan, 1);
}

TEST(AITest, AllShotsAreUniqueAcrossManyShots) {
    BattleshipAI ai;
    std::set<std::pair<int, int>> seen;
    for (int i = 0; i < 100; ++i) {
        Coordinate c = ai.getNextShot();
        EXPECT_TRUE(seen.insert({c.x, c.y}).second)
            << "AI shot (" << c.x << "," << c.y << ") more than once";
        ai.recordShotResult(c, AttackResult::Miss, std::nullopt);
    }
}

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

TEST(AITest, ResetAllowsAllShotsAgain) {
    BattleshipAI ai;
    // Fire 5 shots
    std::set<std::pair<int, int>> firstPass;
    for (int i = 0; i < 5; ++i) {
        Coordinate c = ai.getNextShot();
        firstPass.insert({c.x, c.y});
        ai.recordShotResult(c, AttackResult::Miss, std::nullopt);
    }
    ai.reset();
    // After reset the AI works normally and returns valid cells
    Coordinate c = ai.getNextShot();
    EXPECT_GE(c.x, 0);
    EXPECT_LT(c.x, Board::DEFAULT_SIZE);
    EXPECT_GE(c.y, 0);
    EXPECT_LT(c.y, Board::DEFAULT_SIZE);
}

TEST(AITest, SetDifficultyDoesNotThrow) {
    BattleshipAI ai;
    EXPECT_NO_THROW(ai.setDifficulty(BotDifficulty::Easy));
    EXPECT_NO_THROW(ai.setDifficulty(BotDifficulty::Medium));
    EXPECT_NO_THROW(ai.setDifficulty(BotDifficulty::Hard));
}

TEST(AITest, HandlesSunkResultGracefully) {
    BattleshipAI ai;
    // Hit (5,5) then (6,5), then declare it sunk
    ai.recordShotResult({5, 5}, AttackResult::Hit, std::nullopt);
    ai.recordShotResult({6, 5}, AttackResult::Sunk, ShipType::Destroyer);
    // Subsequent shots must still be valid
    Coordinate c = ai.getNextShot();
    EXPECT_GE(c.x, 0);
    EXPECT_LT(c.x, Board::DEFAULT_SIZE);
}
