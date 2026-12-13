#include <gtest/gtest.h>

#include "controller/LocalMatch.hpp"
#include "network/GameSession.hpp"

// ===========================================================================
// GameSession
// ===========================================================================

TEST(GameSessionTest, DefaultConstructsInPlacementPhase) {
    GameSession s;
    EXPECT_FALSE(s.bothReady());
    EXPECT_FALSE(s.isOver());
}

TEST(GameSessionTest, PlaceShipsValidReturnsTrue) {
    GameSession s(Board::DEFAULT_SIZE, /*useIslands=*/false);;
    std::vector<Protocol::ShipPlacement> p{{4, 0, 0, 0}}; // destroyer (0,0)
    EXPECT_TRUE(s.placeShips(0, p));
}

TEST(GameSessionTest, BothReadyAfterBothPlace) {
    GameSession s(Board::DEFAULT_SIZE, /*useIslands=*/false);;
    std::vector<Protocol::ShipPlacement> p{{4, 0, 0, 0}};
    s.placeShips(0, p);
    EXPECT_FALSE(s.bothReady());
    s.placeShips(1, p);
    EXPECT_TRUE(s.bothReady());
}

TEST(GameSessionTest, FireOutOfTurnFails) {
    GameSession s(Board::DEFAULT_SIZE, /*useIslands=*/false);;
    std::vector<Protocol::ShipPlacement> p{{4, 0, 0, 0}};
    s.placeShips(0, p);
    s.placeShips(1, p);
    // Both placed → finishPlacement was called internally
    auto snap = s.buildSnapshot(0);
    // Whichever player is *not* firing now must be rejected
    int curr = (snap.state == Protocol::UserState::YourTurn) ? 0 : 1;
    EXPECT_FALSE(s.fire(1 - curr, {5, 5}));
}

TEST(GameSessionTest, IsOverFalseAtStart) {
    GameSession s;
    EXPECT_FALSE(s.isOver());
}

TEST(GameSessionTest, BuildSnapshotReturnsPlacementPhase) {
    GameSession s;
    auto snap = s.buildSnapshot(0);
    EXPECT_EQ(snap.state, Protocol::UserState::PlacementPhase);
}

TEST(GameSessionTest, HasAbilityInitiallyTrue) {
    GameSession s;
    EXPECT_TRUE(s.hasAbility(0, Protocol::AbilityType::Sonar));
    EXPECT_TRUE(s.hasAbility(0, Protocol::AbilityType::Torpedo));
    EXPECT_TRUE(s.hasAbility(0, Protocol::AbilityType::BombingRun));
    EXPECT_TRUE(s.hasAbility(1, Protocol::AbilityType::Sonar));
}

TEST(GameSessionTest, UseAbilityReturnsNegativeWhenInvalid) {
    GameSession s;
    // No placement yet, no ships to justify an ability
    EXPECT_LT(s.useAbility(0, Protocol::AbilityType::Sonar, {5, 5}), 0);
}

// ===========================================================================
// LocalMatch
// ===========================================================================

TEST(LocalMatchTest, ConstructsHumanAsPlayer0) {
    LocalMatch m(0, BotDifficulty::Easy);
    EXPECT_FALSE(m.isOver());
}

TEST(LocalMatchTest, ConstructsHumanAsPlayer1) {
    LocalMatch m(1, BotDifficulty::Easy);
    EXPECT_FALSE(m.isOver());
}

TEST(LocalMatchTest, SubmitShotBeforePlacementFails) {
    LocalMatch m(0, BotDifficulty::Easy);
    m.start();
    EXPECT_FALSE(m.submitShot(0, 0));
}

TEST(LocalMatchTest, SubmitPlacementValidReturnsTrue) {
    LocalMatch m(0, BotDifficulty::Easy);
    m.start();
    std::vector<Protocol::ShipPlacement> p = {
        {0, 0, 0, 0}, // Carrier     (0,0)-(4,0)
        {1, 0, 2, 0}, // Battleship  (0,2)-(3,2)
        {2, 0, 4, 0}, // Cruiser     (0,4)-(2,4)
        {3, 0, 6, 0}, // Submarine   (0,6)-(2,6)
        {4, 0, 8, 0}, // Destroyer   (0,8)-(1,8)
    };
    EXPECT_TRUE(m.submitPlacement(p));
}

TEST(LocalMatchTest, ConsumeUpdateInitiallyReturnsSnapshot) {
    LocalMatch m(0, BotDifficulty::Easy);
    auto u = m.consumeUpdate();
    ASSERT_TRUE(u.has_value());
    EXPECT_EQ(u->state, Protocol::UserState::PlacementPhase);
}

TEST(LocalMatchTest, ConsumeUpdateIsIdempotentWhenClean) {
    LocalMatch m(0, BotDifficulty::Easy);
    auto first = m.consumeUpdate();
    ASSERT_TRUE(first.has_value());
    auto second = m.consumeUpdate();
    EXPECT_FALSE(second.has_value());
}

TEST(LocalMatchTest, SubmitPlacementProducesUpdate) {
    LocalMatch m(0, BotDifficulty::Easy);
    m.start();
    (void)m.consumeUpdate(); // drain the initial update
    std::vector<Protocol::ShipPlacement> p = {
        {0, 0, 0, 0},
        {1, 0, 2, 0},
        {2, 0, 4, 0},
        {3, 0, 6, 0},
        {4, 0, 8, 0},
    };
    ASSERT_TRUE(m.submitPlacement(p));
    auto u = m.consumeUpdate();
    EXPECT_TRUE(u.has_value());
}
