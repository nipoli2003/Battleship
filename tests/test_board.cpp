#include <gtest/gtest.h>
#include <random>
#include <stdexcept>
#include "model/Board.hpp"
#include "model/Ship.hpp"
#include "controller/BattleshipEngine.hpp"

TEST(BoardTest, PlaceShipWithinBounds) {
    Board board;
    auto destroyer = std::make_shared<Ship>(ShipType::Destroyer, Orientation::Horizontal);

    EXPECT_TRUE(board.placeShip(destroyer, {0, 0}));
    EXPECT_EQ(board.getCell(0, 0), CellState::Destroyer);
    EXPECT_TRUE(board.hasShipAt(0, 0));
    EXPECT_EQ(board.getCell(1, 0), CellState::Destroyer);
    EXPECT_TRUE(board.hasShipAt(1, 0));
    EXPECT_EQ(board.getCell(2, 0), CellState::Empty);
    EXPECT_FALSE(board.hasShipAt(2, 0));
}

TEST(BoardTest, CannotPlaceShipOutOfBounds) {
    Board board;
    auto carrier = std::make_shared<Ship>(ShipType::Carrier, Orientation::Horizontal);

    EXPECT_FALSE(board.placeShip(carrier, {7, 0}));
}

TEST(BoardTest, AttackHitAndSink) {
    Board board;
    auto destroyer = std::make_shared<Ship>(ShipType::Destroyer, Orientation::Vertical);
    ASSERT_TRUE(board.placeShip(destroyer, {3, 3}));

    EXPECT_EQ(board.receiveAttack({3, 3}), AttackResult::Hit);
    EXPECT_FALSE(destroyer->isSunk());

    EXPECT_EQ(board.receiveAttack({3, 4}), AttackResult::Sunk);
    EXPECT_TRUE(destroyer->isSunk());
    EXPECT_TRUE(board.allShipsSunk());
}

TEST(BoardTest, AttackMissAndDuplicate) {
    Board board;
    EXPECT_EQ(board.receiveAttack({5, 5}), AttackResult::Miss);
    EXPECT_EQ(board.getCell(5, 5), CellState::Miss);

    EXPECT_EQ(board.receiveAttack({5, 5}), AttackResult::Invalid);
}

TEST(BoardTest, RandomShipPlacementValid) {
    Board board;
    board.generateRandomFleet();

    int occupiedCount = 0;
    for (int y = 0; y < board.size(); ++y) {
        for (int x = 0; x < board.size(); ++x) {
            if (board.getCell(x, y) != CellState::Empty) {
                occupiedCount++;
            }
        }
    }
    EXPECT_EQ(occupiedCount, 17);
}

TEST(BoardTest, CannotPlaceOverlappingShip) {
    Board board;
    auto a = std::make_shared<Ship>(ShipType::Destroyer, Orientation::Horizontal);
    auto b = std::make_shared<Ship>(ShipType::Cruiser,    Orientation::Horizontal);
    ASSERT_TRUE(board.placeShip(a, {2, 2}));
    EXPECT_FALSE(board.placeShip(b, {2, 2}));   // overlaps a
}

TEST(BoardTest, VerticalShipCannotOverflowBottom) {
    Board board;
    auto carrier = std::make_shared<Ship>(ShipType::Carrier, Orientation::Vertical);
    // Carrier length 5, board is 10 tall -> y = 5 is the last valid start
    EXPECT_FALSE(board.placeShip(carrier, {0, 6}));
}

TEST(BoardTest, DefaultSizeIsTen) {
    Board board;
    EXPECT_EQ(board.size(), Board::DEFAULT_SIZE);
}

TEST(BoardTest, CustomSizeAllowsCellsBeyondTen) {
    Board board(12);
    EXPECT_EQ(board.size(), 12);

    // (11, 11) only exists on a 12x12 board
    EXPECT_EQ(board.receiveAttack({11, 11}), AttackResult::Miss);
    // (12, 12) is outside
    EXPECT_EQ(board.receiveAttack({12, 12}), AttackResult::Invalid);
}

TEST(BoardTest, InvalidSizeThrows) {
    EXPECT_THROW(Board(Board::MIN_SIZE - 1), std::invalid_argument);
    EXPECT_THROW(Board(Board::MAX_SIZE + 1), std::invalid_argument);
    EXPECT_NO_THROW(Board{Board::MIN_SIZE});
    EXPECT_NO_THROW(Board{Board::MAX_SIZE});
}

TEST(BoardTest, RandomFleetUsesWholeLargeBoard) {
    std::mt19937 rng(42); // fixed seed -> same result every run
    bool usedOuterArea = false;

    for (int run = 0; run < 50 && !usedOuterArea; ++run) {
        Board board(12);
        board.generateRandomFleet(rng);

        int occupied = 0;
        for (int y = 0; y < board.size(); ++y) {
            for (int x = 0; x < board.size(); ++x) {
                if (board.getCell(x, y) != CellState::Empty) {
                    occupied++;
                    if (x >= 10 || y >= 10) usedOuterArea = true;
                }
            }
        }
        EXPECT_EQ(occupied, 17); // 5+4+3+3+2, all ships placed
    }
    EXPECT_TRUE(usedOuterArea);
}

TEST(EngineTest, SnapshotMatchesBoardSize) {
    BattleshipEngine engine(12);
    EXPECT_EQ(engine.boardSize(), 12);

    auto snap = engine.buildPlayerSnapshot(0);
    EXPECT_EQ(snap.yourBoard.size(), 12u * 12u);
    EXPECT_EQ(snap.enemyBoard.size(), 12u * 12u);
}

TEST(EngineTest, DefaultEngineUsesDefaultSize) {
    BattleshipEngine engine;
    EXPECT_EQ(engine.boardSize(), Board::DEFAULT_SIZE);
}

// TEST(EngineTest, PlacementPhaseAndTurnProgression) {
//     BattleshipEngine engine(OpponentType::LocalAI);

//     // 1. Verify engine starts in placement phase
//     EXPECT_EQ(engine.getSnapshot().state, MatchState::PlacementPhase);
//     EXPECT_FALSE(engine.isPlacementComplete());

//     // 2. Cannot fire before finishing placement
//     EXPECT_FALSE(engine.humanFire({0, 0}));

//     // 3. Complete placement
//     engine.randomizeHumanFleet();
//     EXPECT_TRUE(engine.isPlacementComplete());
//     EXPECT_EQ(engine.getSnapshot().state, MatchState::PlayerTurn);

//     // 4. Fire until a miss occurs (hits retain the turn due to the consecutive hit rule)
//     bool missed = false;
//     for (int y = 0; y < Board::SIZE && !missed; ++y) {
//         for (int x = 0; x < Board::SIZE && !missed; ++x) {
//             if (engine.getOpponentBoard().getCell(x, y) == CellState::Empty) {
//                 EXPECT_TRUE(engine.humanFire({x, y}));
//                 missed = true;
//             }
//         }
//     }

//     // After a miss, turn transfers to Opponent
//     EXPECT_EQ(engine.getSnapshot().state, MatchState::OpponentTurn);

//     // AI timer delay simulation: update with 2.0s triggers bot turn
//     engine.update(2.1f);

//     // Turn should either remain OpponentTurn (if bot hit our ship) or return to PlayerTurn (if bot missed)
//     MatchState stateAfterAI = engine.getSnapshot().state;
//     EXPECT_TRUE(stateAfterAI == MatchState::PlayerTurn || stateAfterAI == MatchState::OpponentTurn);
// }