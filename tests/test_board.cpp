#include <gtest/gtest.h>
#include <random>
#include <stdexcept>
#include "model/Board.hpp"
#include "model/Ship.hpp"
#include "controller/BattleshipEngine.hpp"

// ===========================================================================
// Ship
// ===========================================================================

TEST(ShipTest, LengthCarrierIsFive) {
    Ship s(ShipType::Carrier);
    EXPECT_EQ(s.length(), 5);
}

TEST(ShipTest, LengthBattleshipIsFour) {
    Ship s(ShipType::Battleship);
    EXPECT_EQ(s.length(), 4);
}

TEST(ShipTest, LengthCruiserIsThree) {
    Ship s(ShipType::Cruiser);
    EXPECT_EQ(s.length(), 3);
}

TEST(ShipTest, LengthSubmarineIsThree) {
    Ship s(ShipType::Submarine);
    EXPECT_EQ(s.length(), 3);
}

TEST(ShipTest, LengthDestroyerIsTwo) {
    Ship s(ShipType::Destroyer);
    EXPECT_EQ(s.length(), 2);
}

TEST(ShipTest, NamesMatchTypes) {
    EXPECT_EQ(Ship(ShipType::Carrier).name(), "Carrier");
    EXPECT_EQ(Ship(ShipType::Battleship).name(), "Battleship");
    EXPECT_EQ(Ship(ShipType::Cruiser).name(), "Cruiser");
    EXPECT_EQ(Ship(ShipType::Submarine).name(), "Submarine");
    EXPECT_EQ(Ship(ShipType::Destroyer).name(), "Destroyer");
}

TEST(ShipTest, InitialHitsZero) {
    Ship s(ShipType::Cruiser);
    EXPECT_EQ(s.hits(), 0);
    EXPECT_FALSE(s.isSunk());
}

TEST(ShipTest, RegisterHitIncrementsCounter) {
    Ship s(ShipType::Cruiser);
    s.registerHit();
    EXPECT_EQ(s.hits(), 1);
    s.registerHit();
    EXPECT_EQ(s.hits(), 2);
}

TEST(ShipTest, ExtraHitsBeyondLengthAreClamped) {
    Ship s(ShipType::Destroyer); // length 2
    s.registerHit();
    s.registerHit();
    s.registerHit(); // should not go to 3
    EXPECT_EQ(s.hits(), 2);
    EXPECT_TRUE(s.isSunk());
}

TEST(ShipTest, IsSunkAfterAllHits) {
    Ship s(ShipType::Battleship); // length 4
    for (int i = 0; i < 4; ++i) {
        EXPECT_FALSE(s.isSunk());
        s.registerHit();
    }
    EXPECT_TRUE(s.isSunk());
}

TEST(ShipTest, DefaultOrientationIsHorizontal) {
    Ship s(ShipType::Destroyer);
    EXPECT_EQ(s.orientation(), Orientation::Horizontal);
}

TEST(ShipTest, SetOrientationUpdatesField) {
    Ship s(ShipType::Destroyer);
    s.setOrientation(Orientation::Vertical);
    EXPECT_EQ(s.orientation(), Orientation::Vertical);
}

TEST(ShipTest, StandardFleetHasFiveEntries) {
    EXPECT_EQ(standardFleet.size(), 5u);
}

TEST(ShipTest, StandardFleetContainsEveryType) {
    auto contains = [&](ShipType t) {
        for (auto s : standardFleet)
            if (s == t)
                return true;
        return false;
    };
    EXPECT_TRUE(contains(ShipType::Carrier));
    EXPECT_TRUE(contains(ShipType::Battleship));
    EXPECT_TRUE(contains(ShipType::Cruiser));
    EXPECT_TRUE(contains(ShipType::Submarine));
    EXPECT_TRUE(contains(ShipType::Destroyer));
}

// ===========================================================================
// Board
// ===========================================================================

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
