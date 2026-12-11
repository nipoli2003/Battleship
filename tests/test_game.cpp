#include "model/Protocol.hpp"
#include "controller/LocalMatch.hpp"
#include "network/Client.hpp"

#include "helpers.hpp"

#include <gtest/gtest.h>
#include <array>
#include <algorithm>
#include <random>
#include <optional>
#include <variant>

// test to check different game states

static const int PORT = 6534;

namespace {

std::vector<Protocol::ShipPlacement> randomPlacement(unsigned seed) {
    Board board;
    std::mt19937 rng(seed);
    auto fleet = board.generateRandomFleet();
    std::vector<Protocol::ShipPlacement> result;
    for (const auto &[type, coordOrient] : fleet) {
        const auto &[coord, orient] = coordOrient;
        result.push_back({static_cast<int>(type), coord.x, coord.y,
                          orient == Orientation::Horizontal ? 0 : 1});
    }
    std::shuffle(result.begin(), result.end(), rng);
    return result;
}

std::vector<Protocol::ShipPlacement> fixedPlacement() {
    return {
        {0, 0, 0, 0}, {1, 0, 2, 0}, {2, 0, 4, 0},
        {3, 0, 6, 0}, {4, 0, 8, 0},
    };
}

std::optional<std::pair<Protocol::StateUpdate, Protocol::StateUpdate>>
startSession(NetworkClient &alice, NetworkClient &bob,
             const std::vector<Protocol::ShipPlacement> &alicePlacement,
             const std::vector<Protocol::ShipPlacement> &bobPlacement) {
    alice.createLobby(Board::DEFAULT_SIZE, false);
    auto event = waitForEvent(alice);
    if (!event || !std::holds_alternative<Protocol::LobbyCode>(*event))
        return std::nullopt;

    bob.joinLobby(std::get<Protocol::LobbyCode>(*event).code);
    auto bobJoined = waitForEvent(bob);
    auto aliceJoined = waitForEvent(alice);
    auto aliceInitial = waitForEvent(alice);
    auto bobInitial = waitForEvent(bob);
    if (!bobJoined || !aliceJoined || !aliceInitial || !bobInitial ||
        !std::holds_alternative<Protocol::LobbyJoined>(*bobJoined) ||
        !std::holds_alternative<Protocol::LobbyJoined>(*aliceJoined) ||
        !std::holds_alternative<Protocol::StateUpdate>(*aliceInitial) ||
        !std::holds_alternative<Protocol::StateUpdate>(*bobInitial))
        return std::nullopt;

    alice.sendPlaceShips(alicePlacement);
    bob.sendPlaceShips(bobPlacement);

    // One update follows each placement request; use the second one, after
    // both players are ready, as the combat snapshot.
    auto aliceAfterFirst = waitForEvent(alice);
    auto aliceCombat = waitForEvent(alice);
    auto bobAfterFirst = waitForEvent(bob);
    auto bobCombat = waitForEvent(bob);
    if (!aliceAfterFirst || !aliceCombat || !bobAfterFirst || !bobCombat ||
        !std::holds_alternative<Protocol::StateUpdate>(*aliceCombat) ||
        !std::holds_alternative<Protocol::StateUpdate>(*bobCombat))
        return std::nullopt;

    return std::make_pair(std::get<Protocol::StateUpdate>(*aliceCombat),
                          std::get<Protocol::StateUpdate>(*bobCombat));
}

} // namespace

// two clients connect to server, create & join lobby, place ships, start game
TEST(GameTest, TestGameStart) {
    ServerThread st(PORT);

    NetworkClient alice;
    alice.connect("127.0.0.1", PORT);

    NetworkClient bob;
    bob.connect("127.0.0.1", PORT);

    // create lobby
    alice.createLobby(10, false);
    auto event = waitForEvent(alice);

    ASSERT_TRUE(event.has_value());
    EXPECT_TRUE(std::holds_alternative<Protocol::LobbyCode>(*event));

    auto lobbyCode = std::get<Protocol::LobbyCode>(*event);

    // join lobby
    bob.joinLobby(lobbyCode.code);
    event = waitForEvent(bob);

    ASSERT_TRUE(event.has_value());
    EXPECT_TRUE(std::holds_alternative<Protocol::LobbyJoined>(*event));

    // Both clients receive LobbyJoined and an initial placement snapshot.
    // Consume those events before processing the placement responses.
    ASSERT_TRUE(waitForEvent(alice).has_value());
    auto aliceInitial = waitForEvent(alice);
    auto bobInitial = waitForEvent(bob);
    ASSERT_TRUE(aliceInitial.has_value());
    ASSERT_TRUE(bobInitial.has_value());
    EXPECT_TRUE(std::holds_alternative<Protocol::StateUpdate>(*aliceInitial));
    EXPECT_TRUE(std::holds_alternative<Protocol::StateUpdate>(*bobInitial));

    // Use the same deterministic fleet for both players.  This makes the
    // complete game reproducible while still exercising the real network path.
    const std::vector<Protocol::ShipPlacement> placement_vec = {
        {0, 0, 0, 0}, // Carrier     (0,0)-(4,0)
        {1, 0, 2, 0}, // Battleship  (0,2)-(3,2)
        {2, 0, 4, 0}, // Cruiser     (0,4)-(2,4)
        {3, 0, 6, 0}, // Submarine   (0,6)-(2,6)
        {4, 0, 8, 0}, // Destroyer   (0,8)-(1,8)
    };

    alice.sendPlaceShips(placement_vec);
    bob.sendPlaceShips(placement_vec);

    auto aliceAfterAlicePlacement = waitForEvent(alice);
    auto alicePlaced = waitForEvent(alice);
    auto bobAfterAlicePlacement = waitForEvent(bob);
    auto bobPlaced = waitForEvent(bob);
    ASSERT_TRUE(aliceAfterAlicePlacement.has_value());
    ASSERT_TRUE(alicePlaced.has_value());
    ASSERT_TRUE(bobAfterAlicePlacement.has_value());
    ASSERT_TRUE(bobPlaced.has_value());
    ASSERT_TRUE(std::holds_alternative<Protocol::StateUpdate>(*aliceAfterAlicePlacement));
    ASSERT_TRUE(std::holds_alternative<Protocol::StateUpdate>(*alicePlaced));
    ASSERT_TRUE(std::holds_alternative<Protocol::StateUpdate>(*bobAfterAlicePlacement));
    ASSERT_TRUE(std::holds_alternative<Protocol::StateUpdate>(*bobPlaced));

    auto aliceState = std::get<Protocol::StateUpdate>(*alicePlaced);
    auto bobState = std::get<Protocol::StateUpdate>(*bobPlaced);
    EXPECT_NE(aliceState.state, Protocol::UserState::PlacementPhase);
    EXPECT_NE(bobState.state, Protocol::UserState::PlacementPhase);

    // Coordinates of all 17 cells in the opponent's fleet, in order. Hits
    // retain the turn, so this sequence can be sent by the current player.
    const std::vector<std::pair<int, int>> fleetCells = {
        {0, 0}, {1, 0}, {2, 0}, {3, 0}, {4, 0},
        {0, 2}, {1, 2}, {2, 2}, {3, 2},
        {0, 4}, {1, 4}, {2, 4},
        {0, 6}, {1, 6}, {2, 6},
        {0, 8}, {1, 8},
    };

    for (size_t i = 0; i < fleetCells.size(); ++i) {
        const bool aliceTurn = aliceState.state == Protocol::UserState::YourTurn;
        const bool bobTurn = bobState.state == Protocol::UserState::YourTurn;
        ASSERT_NE(aliceTurn, bobTurn);

        auto [x, y] = fleetCells[i];
        if (aliceTurn)
            alice.sendFireShot(x, y);
        else
            bob.sendFireShot(x, y);

        auto nextAlice = waitForEvent(alice);
        auto nextBob = waitForEvent(bob);
        ASSERT_TRUE(nextAlice.has_value());
        ASSERT_TRUE(nextBob.has_value());

        // The server sends a final StateUpdate before GameOver, so the final
        // shot is handled by the same assertions as every other shot.
        ASSERT_TRUE(std::holds_alternative<Protocol::StateUpdate>(*nextAlice));
        ASSERT_TRUE(std::holds_alternative<Protocol::StateUpdate>(*nextBob));
        aliceState = std::get<Protocol::StateUpdate>(*nextAlice);
        bobState = std::get<Protocol::StateUpdate>(*nextBob);

        EXPECT_EQ(aliceState.lastShooter, aliceTurn ? 0 : 1);
        EXPECT_EQ(bobState.lastShooter, aliceTurn ? 0 : 1);
        EXPECT_TRUE(aliceState.lastResult == static_cast<int>(AttackResult::Hit) ||
                    aliceState.lastResult == static_cast<int>(AttackResult::Sunk));
    }

    auto aliceGameOver = waitForEvent(alice);
    auto bobGameOver = waitForEvent(bob);
    ASSERT_TRUE(aliceGameOver.has_value());
    ASSERT_TRUE(bobGameOver.has_value());
    ASSERT_TRUE(std::holds_alternative<Protocol::GameOver>(*aliceGameOver));
    ASSERT_TRUE(std::holds_alternative<Protocol::GameOver>(*bobGameOver));
    const bool aliceWon = aliceState.state == Protocol::UserState::Victory;
    EXPECT_EQ(std::get<Protocol::GameOver>(*aliceGameOver).result,
              aliceWon ? Protocol::UserState::Victory : Protocol::UserState::Defeat);
    EXPECT_EQ(std::get<Protocol::GameOver>(*bobGameOver).result,
              aliceWon ? Protocol::UserState::Defeat : Protocol::UserState::Victory);
}

TEST(GameTest, DisconnectSendsUnmaskedEnemyBoardBeforeGameOver) {
    ServerThread st(PORT);
    NetworkClient alice;
    NetworkClient bob;
    ASSERT_TRUE(alice.connect("127.0.0.1", PORT));
    ASSERT_TRUE(bob.connect("127.0.0.1", PORT));

    auto combat = startSession(alice, bob, fixedPlacement(), fixedPlacement());
    ASSERT_TRUE(combat.has_value());

    // Bob's enemy board is Alice's board. It is masked during combat.
    EXPECT_EQ(combat->second.enemyBoard[0], static_cast<int>(CellState::Empty));

    alice.disconnect();

    auto finalState = waitForEvent(bob);
    ASSERT_TRUE(finalState.has_value());
    ASSERT_TRUE(std::holds_alternative<Protocol::StateUpdate>(*finalState));
    const auto &snapshot = std::get<Protocol::StateUpdate>(*finalState);
    EXPECT_EQ(snapshot.enemyBoard[0], static_cast<int>(CellState::Carrier));

    auto gameOver = waitForEvent(bob);
    ASSERT_TRUE(gameOver.has_value());
    ASSERT_TRUE(std::holds_alternative<Protocol::GameOver>(*gameOver));
    EXPECT_EQ(std::get<Protocol::GameOver>(*gameOver).result,
              Protocol::UserState::Victory);
}

TEST(GameTest, CompletesLocalMatch) {
    LocalMatch match(0, BotDifficulty::Easy, Ms{0});
    match.start();

    const std::vector<Protocol::ShipPlacement> placement = {
        {0, 0, 0, 0}, // Carrier
        {1, 0, 2, 0}, // Battleship
        {2, 0, 4, 0}, // Cruiser
        {3, 0, 6, 0}, // Submarine
        {4, 0, 8, 0}, // Destroyer
    };
    ASSERT_TRUE(match.submitPlacement(placement));

    Protocol::UserState state = Protocol::UserState::PlacementPhase;
    std::array<bool, 100> tried{};
    int shots = 0;

    // The local wrapper exposes only the human perspective. Advance the bot
    // whenever it owns the turn and fire the next untried cell otherwise.
    while (!match.isOver() && shots < 1000) {
        if (auto update = match.consumeUpdate())
            state = update->state;

        if (state == Protocol::UserState::YourTurn) {
            int cell = 0;
            while (cell < 100 && tried[cell])
                ++cell;
            ASSERT_LT(cell, 100);
            tried[cell] = true;
            ASSERT_TRUE(match.submitShot(cell % 10, cell / 10));
            ++shots;
        } else {
            match.tick();
        }
    }

    EXPECT_TRUE(match.isOver());
    EXPECT_LT(shots, 1000);
    auto finalUpdate = match.consumeUpdate();
    ASSERT_TRUE(finalUpdate.has_value());
    EXPECT_TRUE(finalUpdate->state == Protocol::UserState::Victory ||
                finalUpdate->state == Protocol::UserState::Defeat);
}

TEST(GameTest, CreatesAndJoinsLobby) {
    ServerThread st(PORT);
    NetworkClient alice, bob;
    ASSERT_TRUE(alice.connect("127.0.0.1", PORT));
    ASSERT_TRUE(bob.connect("127.0.0.1", PORT));
    alice.createLobby(Board::DEFAULT_SIZE, false);
    auto created = waitForEvent(alice);
    ASSERT_TRUE(created.has_value());
    ASSERT_TRUE(std::holds_alternative<Protocol::LobbyCode>(*created));
    bob.joinLobby(std::get<Protocol::LobbyCode>(*created).code);
    auto bobJoined = waitForEvent(bob);
    auto aliceJoined = waitForEvent(alice);
    ASSERT_TRUE(bobJoined.has_value());
    ASSERT_TRUE(aliceJoined.has_value());
    EXPECT_TRUE(std::holds_alternative<Protocol::LobbyJoined>(*bobJoined));
    EXPECT_TRUE(std::holds_alternative<Protocol::LobbyJoined>(*aliceJoined));
}

TEST(GameTest, PlacesShipsAndStartsPlaying) {
    ServerThread st(PORT);
    NetworkClient alice, bob;
    ASSERT_TRUE(alice.connect("127.0.0.1", PORT));
    ASSERT_TRUE(bob.connect("127.0.0.1", PORT));
    alice.createLobby(Board::DEFAULT_SIZE, false);
    auto created = waitForEvent(alice);
    ASSERT_TRUE(created.has_value());
    bob.joinLobby(std::get<Protocol::LobbyCode>(*created).code);
    ASSERT_TRUE(waitForEvent(bob).has_value());
    ASSERT_TRUE(waitForEvent(alice).has_value());
    ASSERT_TRUE(waitForEvent(alice).has_value());
    ASSERT_TRUE(waitForEvent(bob).has_value());
    auto placement = fixedPlacement();
    alice.sendPlaceShips(placement);
    bob.sendPlaceShips(placement);
    ASSERT_TRUE(waitForEvent(alice).has_value());
    auto aliceCombat = waitForEvent(alice);
    ASSERT_TRUE(waitForEvent(bob).has_value());
    auto bobCombat = waitForEvent(bob);
    ASSERT_TRUE(aliceCombat.has_value());
    ASSERT_TRUE(bobCombat.has_value());
    ASSERT_TRUE(std::holds_alternative<Protocol::StateUpdate>(*aliceCombat));
    ASSERT_TRUE(std::holds_alternative<Protocol::StateUpdate>(*bobCombat));
    EXPECT_NE(std::get<Protocol::StateUpdate>(*aliceCombat).state,
              Protocol::UserState::PlacementPhase);
}

TEST(GameTest, UsesSpecialAbilityDuringGame) {
    ServerThread st(PORT);
    NetworkClient alice, bob;
    ASSERT_TRUE(alice.connect("127.0.0.1", PORT));
    ASSERT_TRUE(bob.connect("127.0.0.1", PORT));
    alice.createLobby(Board::DEFAULT_SIZE, false);
    auto created = waitForEvent(alice);
    ASSERT_TRUE(created.has_value());
    bob.joinLobby(std::get<Protocol::LobbyCode>(*created).code);
    ASSERT_TRUE(waitForEvent(bob).has_value());
    ASSERT_TRUE(waitForEvent(alice).has_value());
    ASSERT_TRUE(waitForEvent(alice).has_value());
    ASSERT_TRUE(waitForEvent(bob).has_value());
    auto placement = fixedPlacement();
    alice.sendPlaceShips(placement);
    bob.sendPlaceShips(placement);
    ASSERT_TRUE(waitForEvent(alice).has_value());
    auto a = waitForEvent(alice);
    ASSERT_TRUE(waitForEvent(bob).has_value());
    auto b = waitForEvent(bob);
    ASSERT_TRUE(a.has_value() && b.has_value());
    ASSERT_TRUE(std::holds_alternative<Protocol::StateUpdate>(*a));
    ASSERT_TRUE(std::holds_alternative<Protocol::StateUpdate>(*b));
    const bool aliceTurn = std::get<Protocol::StateUpdate>(*a).state == Protocol::UserState::YourTurn;
    (aliceTurn ? alice : bob).sendUseAbility(0, 1, 1, 0);
    auto abilityA = waitForEvent(alice);
    auto abilityB = waitForEvent(bob);
    ASSERT_TRUE(abilityA.has_value() && abilityB.has_value());
    ASSERT_TRUE(std::holds_alternative<Protocol::StateUpdate>(*abilityA));
    EXPECT_EQ(std::get<Protocol::StateUpdate>(*abilityA).lastAbilityType, 0);
}

TEST(GameTest, CompletesRandomNetworkGame) {
    ServerThread st(PORT);
    NetworkClient alice, bob;
    ASSERT_TRUE(alice.connect("127.0.0.1", PORT));
    ASSERT_TRUE(bob.connect("127.0.0.1", PORT));
    alice.createLobby(Board::DEFAULT_SIZE, false);
    auto created = waitForEvent(alice);
    ASSERT_TRUE(created.has_value());
    bob.joinLobby(std::get<Protocol::LobbyCode>(*created).code);
    ASSERT_TRUE(waitForEvent(bob).has_value());
    ASSERT_TRUE(waitForEvent(alice).has_value());
    ASSERT_TRUE(waitForEvent(alice).has_value());
    ASSERT_TRUE(waitForEvent(bob).has_value());
    std::mt19937 placementRng(42);
    Board boardA, boardB;
    auto fleetA = boardA.generateRandomFleet();
    auto fleetB = boardB.generateRandomFleet();
    auto convert = [](const FleetPlacement &fleet) {
        std::vector<Protocol::ShipPlacement> out;
        for (const auto &[type, coordOrient] : fleet) {
            const auto &[coord, orient] = coordOrient;
            out.push_back({static_cast<int>(type), coord.x, coord.y,
                           orient == Orientation::Horizontal ? 0 : 1});
        }
        return out;
    };
    alice.sendPlaceShips(convert(fleetA));
    bob.sendPlaceShips(convert(fleetB));
    ASSERT_TRUE(waitForEvent(alice).has_value());
    auto aliceStateEvent = waitForEvent(alice);
    ASSERT_TRUE(waitForEvent(bob).has_value());
    auto bobStateEvent = waitForEvent(bob);
    ASSERT_TRUE(aliceStateEvent.has_value() && bobStateEvent.has_value());
    auto aliceState = std::get<Protocol::StateUpdate>(*aliceStateEvent);
    auto bobState = std::get<Protocol::StateUpdate>(*bobStateEvent);
    std::vector<std::pair<int, int>> aliceTargets;
    std::vector<std::pair<int, int>> bobTargets;
    for (int y = 0; y < 10; ++y)
        for (int x = 0; x < 10; ++x)
            aliceTargets.emplace_back(x, y), bobTargets.emplace_back(x, y);
    std::shuffle(aliceTargets.begin(), aliceTargets.end(), placementRng);
    std::shuffle(bobTargets.begin(), bobTargets.end(), placementRng);
    size_t aliceTarget = 0;
    size_t bobTarget = 0;
    while (true) {
        if (aliceState.state != Protocol::UserState::YourTurn &&
            aliceState.state != Protocol::UserState::OpponentTurn)
            break;
        const bool aliceTurn = aliceState.state == Protocol::UserState::YourTurn;
        auto [x, y] = aliceTurn ? aliceTargets[aliceTarget++]
                                : bobTargets[bobTarget++];
        if (aliceTurn) alice.sendFireShot(x, y); else bob.sendFireShot(x, y);
        auto ae = waitForEvent(alice);
        auto be = waitForEvent(bob);
        ASSERT_TRUE(ae.has_value() && be.has_value());
        ASSERT_TRUE(std::holds_alternative<Protocol::StateUpdate>(*ae));
        ASSERT_TRUE(std::holds_alternative<Protocol::StateUpdate>(*be));
        aliceState = std::get<Protocol::StateUpdate>(*ae);
        bobState = std::get<Protocol::StateUpdate>(*be);
        if (aliceState.state == Protocol::UserState::Victory ||
            aliceState.state == Protocol::UserState::Defeat) break;
    }
    auto gameA = waitForEvent(alice);
    auto gameB = waitForEvent(bob);
    ASSERT_TRUE(gameA.has_value() && gameB.has_value());
    ASSERT_TRUE(std::holds_alternative<Protocol::GameOver>(*gameA));
    ASSERT_TRUE(std::holds_alternative<Protocol::GameOver>(*gameB));
    EXPECT_NE(std::get<Protocol::GameOver>(*gameA).result,
              std::get<Protocol::GameOver>(*gameB).result);
}
