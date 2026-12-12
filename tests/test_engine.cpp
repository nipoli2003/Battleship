#include <gtest/gtest.h>

#include "controller/BattleshipEngine.hpp"
#include "model/Board.hpp"
#include "model/Protocol.hpp"
#include "model/Ship.hpp"

// ---------------------------------------------------------------------------
// Small helpers shared by the engine tests
// ---------------------------------------------------------------------------

namespace {

// Fleet with a single destroyer; handy for short, deterministic games.
FleetPlacement oneDestroyer(int x, int y, Orientation o = Orientation::Horizontal) {
    return FleetPlacement{{ShipType::Destroyer, {{x, y}, o}}};
}

// Which player is currently allowed to act, according to the neutral snapshot.
// Player 0 acts on MatchState::PlayerTurn, player 1 on MatchState::OpponentTurn.
int currentPlayer(const BattleshipEngine &e) {
    return e.getSnapshot().state == MatchState::PlayerTurn ? 0 : 1;
}

// Force the engine so that it's `playerIdx`'s turn, using misses in column 9
// (all tests place ships away from column 9 so those cells stay empty).
void forceTurn(BattleshipEngine &e, int playerIdx) {
    Coordinate empties[] = {{9, 0}, {9, 1}, {9, 2}, {9, 3}, {9, 4}, {9, 5}, {9, 6}, {9, 7}, {9, 8}, {9, 9}};
    int idx = 0;
    while (currentPlayer(e) != playerIdx && idx < 10) {
        e.fire(currentPlayer(e), empties[idx++]);
    }
}

// Read a cell out of the flattened protocol board (row-major, y * SIZE + x).
CellState cellAt(const std::vector<int> &board, int x, int y) {
    return static_cast<CellState>(board[y * Board::DEFAULT_SIZE + x]);
}

// Place the same random fleet for both players and finish placement, so the
// engine is in a combat state. Returns the player whose turn it is.
int startCombat(BattleshipEngine &e) {
    Board scratch;
    auto fleet = scratch.generateRandomFleet();
    e.placeShips(0, fleet);
    e.placeShips(1, fleet);
    e.finishPlacement();
    return currentPlayer(e);
}

} // namespace

// ===========================================================================
// BattleshipEngine – lifecycle / placement
// ===========================================================================

TEST(EngineTest, StartsInPlacementPhase) {
    BattleshipEngine e;
    EXPECT_EQ(e.getSnapshot().state, MatchState::PlacementPhase);
}

TEST(EngineTest, InitiallyNeitherPlayerReady) {
    BattleshipEngine e;
    EXPECT_FALSE(e.isPlacementDone(0));
    EXPECT_FALSE(e.isPlacementDone(1));
    EXPECT_FALSE(e.bothReady());
}

TEST(EngineTest, PlaceShipsMarksPlayerReady) {
    BattleshipEngine e;
    EXPECT_TRUE(e.placeShips(0, oneDestroyer(0, 0)));
    EXPECT_TRUE(e.isPlacementDone(0));
    EXPECT_FALSE(e.isPlacementDone(1));
    EXPECT_FALSE(e.bothReady());
}

TEST(EngineTest, BothReadyAfterBothPlace) {
    BattleshipEngine e;
    EXPECT_TRUE(e.placeShips(0, oneDestroyer(0, 0)));
    EXPECT_TRUE(e.placeShips(1, oneDestroyer(0, 9)));
    EXPECT_TRUE(e.bothReady());
}

TEST(EngineTest, PlaceShipsInvalidReturnsFalseAndKeepsNotReady) {
    BattleshipEngine e;
    // Carrier length 5 at (8,8) horizontal would run off the board.
    EXPECT_FALSE(e.placeShips(0, FleetPlacement{
                                     {ShipType::Carrier, {{8, 8}, Orientation::Horizontal}}}));
    EXPECT_FALSE(e.isPlacementDone(0));
}

TEST(EngineTest, PlaceShipsTwiceForSamePlayerFails) {
    BattleshipEngine e;
    EXPECT_TRUE(e.placeShips(0, oneDestroyer(0, 0)));
    EXPECT_FALSE(e.placeShips(0, oneDestroyer(5, 5)));
}

TEST(EngineTest, StartNewGameResetsPlacement) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, oneDestroyer(0, 9));
    e.startNewGame();
    EXPECT_FALSE(e.isPlacementDone(0));
    EXPECT_FALSE(e.isPlacementDone(1));
    EXPECT_EQ(e.getSnapshot().state, MatchState::PlacementPhase);
}

TEST(EngineTest, FinishPlacementSetsCombatTurnState) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, oneDestroyer(0, 9));
    e.finishPlacement();
    auto s = e.getSnapshot().state;
    EXPECT_TRUE(s == MatchState::PlayerTurn || s == MatchState::OpponentTurn);
}

// ===========================================================================
// BattleshipEngine – firing
// ===========================================================================

TEST(EngineTest, FireOutOfTurnFails) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, oneDestroyer(0, 9));
    e.finishPlacement();

    int curr = currentPlayer(e);
    int other = 1 - curr;
    EXPECT_FALSE(e.fire(other, {5, 5}));
}

TEST(EngineTest, FireAtMissPassesTurn) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, oneDestroyer(0, 9));
    e.finishPlacement();

    int curr = currentPlayer(e);
    auto before = e.getSnapshot().state;
    EXPECT_TRUE(e.fire(curr, {5, 5})); // empty cell
    auto after = e.getSnapshot().state;
    EXPECT_NE(before, after);
}

TEST(EngineTest, FireAtHitKeepsTurn) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, oneDestroyer(0, 9));
    e.finishPlacement();

    int curr = currentPlayer(e);
    Coordinate hit = (curr == 0) ? Coordinate{0, 9} : Coordinate{0, 0};
    auto before = e.getSnapshot().state;
    EXPECT_TRUE(e.fire(curr, hit));
    auto after = e.getSnapshot().state;
    EXPECT_EQ(before, after);
}

TEST(EngineTest, FireAtSameCellTwiceReturnsFalse) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, oneDestroyer(0, 9));
    e.finishPlacement();

    forceTurn(e, 0);
    EXPECT_TRUE(e.fire(0, {5, 5})); // miss
    forceTurn(e, 0);
    EXPECT_FALSE(e.fire(0, {5, 5})); // already shot
}

TEST(EngineTest, FireOutOfBoundsReturnsFalse) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, oneDestroyer(0, 9));
    e.finishPlacement();

    forceTurn(e, 0);
    EXPECT_FALSE(e.fire(0, {-1, 0}));
    EXPECT_FALSE(e.fire(0, {e.boardSize(), 0}));
}

TEST(EngineTest, SinkReportsSunkResult) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, oneDestroyer(0, 9));
    e.finishPlacement();

    forceTurn(e, 0);
    EXPECT_TRUE(e.fire(0, {0, 9}));
    EXPECT_EQ(e.getSnapshot().lastResult, AttackResult::Hit);

    EXPECT_TRUE(e.fire(0, {1, 9}));
    EXPECT_EQ(e.getSnapshot().lastResult, AttackResult::Sunk);
}

TEST(EngineTest, GameOverWhenAllShipsSunk) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, oneDestroyer(0, 9));
    e.finishPlacement();

    int curr = currentPlayer(e);
    if (curr == 0) {
        e.fire(0, {0, 9});
        e.fire(0, {1, 9});
        EXPECT_EQ(e.getSnapshot().state, MatchState::Victory);
    } else {
        e.fire(1, {0, 0});
        e.fire(1, {1, 0});
        EXPECT_EQ(e.getSnapshot().state, MatchState::Defeat);
    }
}

TEST(EngineTest, SnapshotReflectsLastShot) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, oneDestroyer(0, 9));
    e.finishPlacement();

    forceTurn(e, 0);
    e.fire(0, {0, 9});
    EXPECT_EQ(e.getSnapshot().lastShooter, 0);
    EXPECT_EQ(e.getSnapshot().lastResult, AttackResult::Hit);
}

TEST(EngineTest, TurnNumberIncreasesOnMiss) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, oneDestroyer(0, 9));
    e.finishPlacement();

    int curr = currentPlayer(e);
    int before = e.getSnapshot().turnNumber;
    e.fire(curr, {5, 5});
    EXPECT_EQ(e.getSnapshot().turnNumber, before + 1);
}

// ===========================================================================
// BattleshipEngine – player snapshots
// ===========================================================================

TEST(EngineTest, BuildPlayerSnapshotShowsOwnShips) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, oneDestroyer(0, 9));

    auto snap = e.buildPlayerSnapshot(0);
    EXPECT_EQ(cellAt(snap.yourBoard, 0, 0), CellState::Destroyer);
    EXPECT_EQ(cellAt(snap.yourBoard, 1, 0), CellState::Destroyer);
}

TEST(EngineTest, BuildPlayerSnapshotHidesEnemyShips) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, oneDestroyer(0, 9));

    auto snap = e.buildPlayerSnapshot(0);
    EXPECT_EQ(cellAt(snap.enemyBoard, 0, 9), CellState::Empty);
    EXPECT_EQ(cellAt(snap.enemyBoard, 1, 9), CellState::Empty);
}

TEST(EngineTest, BuildPlayerSnapshotRevealsHitsOnEnemyBoard) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, oneDestroyer(0, 9));
    e.finishPlacement();

    forceTurn(e, 0);
    e.fire(0, {0, 9}); // hit P1's ship

    auto snap = e.buildPlayerSnapshot(0);
    EXPECT_EQ(cellAt(snap.enemyBoard, 0, 9), CellState::Hit);
}

TEST(EngineTest, BuildPlayerSnapshotRevealsEnemyShipsAfterGameOver) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, oneDestroyer(0, 9));
    e.finishPlacement();

    forceTurn(e, 0);
    ASSERT_TRUE(e.fire(0, {0, 9}));
    ASSERT_TRUE(e.fire(0, {1, 9}));

    auto snap = e.buildPlayerSnapshot(0);
    EXPECT_EQ(snap.state, Protocol::UserState::Victory);
    // Sunk cells retain their hit marker, but are no longer masked as Empty.
    EXPECT_EQ(cellAt(snap.enemyBoard, 0, 9), CellState::Hit);
    EXPECT_EQ(cellAt(snap.enemyBoard, 1, 9), CellState::Hit);
}

TEST(EngineTest, BuildPlayerSnapshotFlipsForPlayer1) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, oneDestroyer(0, 9));

    auto snap1 = e.buildPlayerSnapshot(1);
    EXPECT_EQ(cellAt(snap1.yourBoard, 0, 9), CellState::Destroyer);
    EXPECT_EQ(cellAt(snap1.enemyBoard, 0, 0), CellState::Empty);
}

TEST(EngineTest, BuildPlayerSnapshotAbilityCharges) {
    BattleshipEngine e;
    auto snap = e.buildPlayerSnapshot(0);
    ASSERT_EQ(snap.ability_charges.size(),
              static_cast<size_t>(Protocol::ABILITY_COUNT));
    EXPECT_EQ(snap.ability_charges[0], Protocol::START_CHARGES[0]);
    EXPECT_EQ(snap.ability_charges[1], Protocol::START_CHARGES[1]);
    EXPECT_EQ(snap.ability_charges[2], Protocol::START_CHARGES[2]);
}

TEST(EngineTest, BuildPlayerSnapshotPlacementPhaseState) {
    BattleshipEngine e;
    auto snap = e.buildPlayerSnapshot(0);
    EXPECT_EQ(snap.state, Protocol::UserState::PlacementPhase);
}

// ===========================================================================
// BattleshipEngine – abilities
// ===========================================================================

TEST(EngineTest, InitialAbilityChargesMatchProtocol) {
    BattleshipEngine e;
    EXPECT_EQ(e.getAbilityCharges(0, Protocol::AbilityType::Sonar),
              Protocol::START_CHARGES[0]);
    EXPECT_EQ(e.getAbilityCharges(0, Protocol::AbilityType::Torpedo),
              Protocol::START_CHARGES[1]);
    EXPECT_EQ(e.getAbilityCharges(0, Protocol::AbilityType::BombingRun),
              Protocol::START_CHARGES[2]);
}

TEST(EngineTest, UseSonarOutOfTurnFails) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, oneDestroyer(5, 5));
    e.finishPlacement();

    int curr = currentPlayer(e);
    int other = 1 - curr;
    EXPECT_EQ(e.useAbility(other, Protocol::AbilityType::Sonar, {5, 5}), -1);
}

TEST(EngineTest, UseSonarWithoutDestroyerFails) {
    BattleshipEngine e;
    // No destroyer for player 0
    e.placeShips(0, FleetPlacement{
                        {ShipType::Carrier, {{0, 0}, Orientation::Horizontal}}});
    e.placeShips(1, oneDestroyer(5, 5));
    e.finishPlacement();

    forceTurn(e, 0);
    EXPECT_EQ(e.useAbility(0, Protocol::AbilityType::Sonar, {5, 5}), -1);
}

TEST(EngineTest, UseSonarAtBoardEdgeFails) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, oneDestroyer(5, 5));
    e.finishPlacement();

    forceTurn(e, 0);
    EXPECT_EQ(e.useAbility(0, Protocol::AbilityType::Sonar, {0, 5}), -1);
    EXPECT_EQ(e.getAbilityCharges(0, Protocol::AbilityType::Sonar), 1);
}

TEST(EngineTest, UseSonarRequiresAnInteriorTarget) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, oneDestroyer(5, 5));
    e.finishPlacement();

    forceTurn(e, 0);
    EXPECT_EQ(e.useAbility(0, Protocol::AbilityType::Sonar, {9, 9}), -1);
    EXPECT_EQ(e.getAbilityCharges(0, Protocol::AbilityType::Sonar), 1);
    EXPECT_EQ(e.useAbility(0, Protocol::AbilityType::Sonar, {5, 5}), 1);
}

TEST(EngineTest, SonarPassesTurnAndIncrementsTurnNumber) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, oneDestroyer(5, 5));
    e.finishPlacement();

    forceTurn(e, 0);
    const int before = e.getSnapshot().turnNumber;
    ASSERT_EQ(e.useAbility(0, Protocol::AbilityType::Sonar, {5, 5}), 1);
    EXPECT_EQ(e.getSnapshot().turnNumber, before + 1);
    EXPECT_EQ(e.getSnapshot().state, MatchState::OpponentTurn);
}

TEST(EngineTest, UseSonarReturnsShipCount) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, oneDestroyer(5, 5));
    e.finishPlacement();

    forceTurn(e, 0);
    EXPECT_EQ(e.useAbility(0, Protocol::AbilityType::Sonar, {5, 5}), 1);
}

TEST(EngineTest, UseSonarConsumesCharge) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, oneDestroyer(5, 5));
    e.finishPlacement();

    forceTurn(e, 0);
    e.useAbility(0, Protocol::AbilityType::Sonar, {5, 5});
    EXPECT_EQ(e.getAbilityCharges(0, Protocol::AbilityType::Sonar), 0);
}

TEST(EngineTest, UseSonarTwiceFails) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, oneDestroyer(5, 5));
    e.finishPlacement();

    forceTurn(e, 0);
    ASSERT_GE(e.useAbility(0, Protocol::AbilityType::Sonar, {5, 5}), 0);
    forceTurn(e, 0);
    EXPECT_EQ(e.useAbility(0, Protocol::AbilityType::Sonar, {5, 5}), -1);
}

TEST(EngineTest, UseTorpedoWithoutSubmarineFails) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, FleetPlacement{
                        {ShipType::Submarine, {{5, 5}, Orientation::Horizontal}}});
    e.finishPlacement();

    forceTurn(e, 0);
    EXPECT_EQ(e.useAbility(0, Protocol::AbilityType::Torpedo,
                           {0, 5}, Orientation::Horizontal),
              -1);
}

TEST(EngineTest, UseTorpedoHitsShip) {
    BattleshipEngine e;
    e.placeShips(0, FleetPlacement{
                        {ShipType::Submarine, {{0, 0}, Orientation::Horizontal}}});
    e.placeShips(1, FleetPlacement{
                        {ShipType::Submarine, {{5, 5}, Orientation::Horizontal}}});
    e.finishPlacement();

    forceTurn(e, 0);
    EXPECT_EQ(e.useAbility(0, Protocol::AbilityType::Torpedo,
                           {0, 5}, Orientation::Horizontal),
              1);
}

TEST(EngineTest, UseTorpedoMisses) {
    BattleshipEngine e;
    e.placeShips(0, FleetPlacement{
                        {ShipType::Submarine, {{0, 0}, Orientation::Horizontal}}});
    e.placeShips(1, FleetPlacement{
                        {ShipType::Submarine, {{5, 5}, Orientation::Horizontal}}});
    e.finishPlacement();

    forceTurn(e, 0);
    // Row 0 has no enemy ship
    EXPECT_EQ(e.useAbility(0, Protocol::AbilityType::Torpedo,
                           {0, 0}, Orientation::Horizontal),
              0);
}

TEST(EngineTest, UseTorpedoConsumesCharge) {
    BattleshipEngine e;
    e.placeShips(0, FleetPlacement{
                        {ShipType::Submarine, {{0, 0}, Orientation::Horizontal}}});
    e.placeShips(1, oneDestroyer(5, 5));
    e.finishPlacement();

    forceTurn(e, 0);
    e.useAbility(0, Protocol::AbilityType::Torpedo, {0, 0}, Orientation::Horizontal);
    EXPECT_EQ(e.getAbilityCharges(0, Protocol::AbilityType::Torpedo), 0);
}

TEST(EngineTest, UseBombingRunWithoutCarrierFails) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, FleetPlacement{
                        {ShipType::Carrier, {{5, 5}, Orientation::Horizontal}}});
    e.finishPlacement();

    forceTurn(e, 0);
    EXPECT_EQ(e.useAbility(0, Protocol::AbilityType::BombingRun,
                           {5, 5}, Orientation::Horizontal),
              -1);
}

TEST(EngineTest, UseBombingRunDealsDamage) {
    BattleshipEngine e;
    e.placeShips(0, FleetPlacement{
                        {ShipType::Carrier, {{0, 0}, Orientation::Horizontal}}});
    e.placeShips(1, FleetPlacement{
                        {ShipType::Carrier, {{5, 5}, Orientation::Horizontal}}});
    e.finishPlacement();

    forceTurn(e, 0);
    // Bombing run covers 3 cells starting at (5,5), all inside P1's carrier.
    EXPECT_EQ(e.useAbility(0, Protocol::AbilityType::BombingRun,
                           {5, 5}, Orientation::Horizontal),
              3);
}

TEST(EngineTest, AbilityLogsPopulatedAfterTorpedo) {
    BattleshipEngine e;
    e.placeShips(0, FleetPlacement{
                        {ShipType::Submarine, {{0, 0}, Orientation::Horizontal}}});
    e.placeShips(1, oneDestroyer(5, 5));
    e.finishPlacement();

    forceTurn(e, 0);
    e.useAbility(0, Protocol::AbilityType::Torpedo, {0, 0}, Orientation::Horizontal);

    auto snap = e.buildPlayerSnapshot(0);
    EXPECT_FALSE(snap.abilityLogs.empty());
}

TEST(EngineTest, TurnNumberIncreasesOnSonar) {
    BattleshipEngine e;
    e.placeShips(0, oneDestroyer(0, 0));
    e.placeShips(1, oneDestroyer(5, 5));
    e.finishPlacement();

    forceTurn(e, 0);
    int before = e.getSnapshot().turnNumber;
    e.useAbility(0, Protocol::AbilityType::Sonar, {5, 5});
    EXPECT_EQ(e.getSnapshot().turnNumber, before + 1);
}
