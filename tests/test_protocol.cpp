#include <gtest/gtest.h>

#include "model/Protocol.hpp"

#include <string>
#include <vector>

// ===========================================================================
// Protocol – message type values / constants
// ===========================================================================

TEST(ProtocolTest, MsgTypeValues) {
    EXPECT_EQ(static_cast<int>(Protocol::CREATE_LOBBY), 0);
    EXPECT_EQ(static_cast<int>(Protocol::JOIN_LOBBY), 1);
    EXPECT_EQ(static_cast<int>(Protocol::PLACE_SHIPS), 2);
    EXPECT_EQ(static_cast<int>(Protocol::FIRE_SHOT), 3);
    EXPECT_EQ(static_cast<int>(Protocol::USE_ABILITY), 4);
    EXPECT_EQ(static_cast<int>(Protocol::LOBBY_CODE), 5);
    EXPECT_EQ(static_cast<int>(Protocol::LOBBY_JOINED), 6);
    EXPECT_EQ(static_cast<int>(Protocol::LOBBY_ERROR), 7);
    EXPECT_EQ(static_cast<int>(Protocol::STATE_UPDATE), 8);
    EXPECT_EQ(static_cast<int>(Protocol::GAME_OVER), 9);
    EXPECT_EQ(static_cast<int>(Protocol::SERVER_ERROR), 10);
}

TEST(ProtocolTest, AbilityTypeValues) {
    EXPECT_EQ(static_cast<int>(Protocol::AbilityType::Sonar), 0);
    EXPECT_EQ(static_cast<int>(Protocol::AbilityType::Torpedo), 1);
    EXPECT_EQ(static_cast<int>(Protocol::AbilityType::BombingRun), 2);
}

TEST(ProtocolTest, AbilityCountIsThree) {
    EXPECT_EQ(Protocol::ABILITY_COUNT, 3);
}

TEST(ProtocolTest, StartChargesAreOneOneThree) {
    EXPECT_EQ(Protocol::START_CHARGES[0], 1);
    EXPECT_EQ(Protocol::START_CHARGES[1], 1);
    EXPECT_EQ(Protocol::START_CHARGES[2], 3);
}

TEST(ProtocolTest, UserStateValues) {
    EXPECT_EQ(static_cast<int>(Protocol::UserState::None), 0);
    EXPECT_EQ(static_cast<int>(Protocol::UserState::PlacementPhase), 1);
    EXPECT_EQ(static_cast<int>(Protocol::UserState::YourTurn), 2);
    EXPECT_EQ(static_cast<int>(Protocol::UserState::OpponentTurn), 3);
    EXPECT_EQ(static_cast<int>(Protocol::UserState::Victory), 4);
    EXPECT_EQ(static_cast<int>(Protocol::UserState::Defeat), 5);
}

// ===========================================================================
// Protocol – peek_type
// ===========================================================================

TEST(ProtocolTest, PeekTypeCreateLobby) {
    EXPECT_EQ(Protocol::peek_type(R"({"type":0})"), Protocol::CREATE_LOBBY);
}

TEST(ProtocolTest, PeekTypeJoinLobby) {
    EXPECT_EQ(Protocol::peek_type(R"({"type":1})"), Protocol::JOIN_LOBBY);
}

TEST(ProtocolTest, PeekTypePlaceShips) {
    EXPECT_EQ(Protocol::peek_type(R"({"type":2})"), Protocol::PLACE_SHIPS);
}

TEST(ProtocolTest, PeekTypeFireShot) {
    EXPECT_EQ(Protocol::peek_type(R"({"type":3})"), Protocol::FIRE_SHOT);
}

TEST(ProtocolTest, PeekTypeUseAbility) {
    EXPECT_EQ(Protocol::peek_type(R"({"type":4})"), Protocol::USE_ABILITY);
}

TEST(ProtocolTest, PeekTypeLobbyCode) {
    EXPECT_EQ(Protocol::peek_type(R"({"type":5})"), Protocol::LOBBY_CODE);
}

TEST(ProtocolTest, PeekTypeStateUpdate) {
    EXPECT_EQ(Protocol::peek_type(R"({"type":8})"), Protocol::STATE_UPDATE);
}

TEST(ProtocolTest, PeekTypeGameOver) {
    EXPECT_EQ(Protocol::peek_type(R"({"type":9})"), Protocol::GAME_OVER);
}

TEST(ProtocolTest, PeekTypeServerError) {
    EXPECT_EQ(Protocol::peek_type(R"({"type":10})"), Protocol::SERVER_ERROR);
}

TEST(ProtocolTest, PeekTypeIgnoresUnknownKeys) {
    // Glaze config uses error_on_unknown_keys = false, so extra keys are fine.
    EXPECT_EQ(Protocol::peek_type(R"({"type":3,"extra":"ignored"})"),
              Protocol::FIRE_SHOT);
}

TEST(ProtocolTest, PeekTypeBadPayloadThrows) {
    EXPECT_THROW(Protocol::peek_type("this is not json"),
                 std::runtime_error);
}

// ===========================================================================
// Protocol – serialization basics
// ===========================================================================

TEST(ProtocolTest, ToJsonEndsWithNewline) {
    auto s = Protocol::to_json(Protocol::CreateLobby{});
    ASSERT_FALSE(s.empty());
    EXPECT_EQ(s.back(), '\n');
}

TEST(ProtocolTest, ToJsonContainsTypeField) {
    auto s = Protocol::to_json(Protocol::CreateLobby{});
    EXPECT_NE(s.find("\"type\""), std::string::npos);
}

// ===========================================================================
// Protocol – roundtrips
// ===========================================================================

TEST(ProtocolTest, JoinLobbyRoundtrip) {
    Protocol::JoinLobby msg;
    msg.code = "482915";
    auto parsed = Protocol::from_json<Protocol::JoinLobby>(
        Protocol::to_json(msg));
    EXPECT_EQ(parsed.code, "482915");
    EXPECT_EQ(static_cast<int>(parsed.type),
              static_cast<int>(Protocol::JOIN_LOBBY));
}

TEST(ProtocolTest, FireShotRoundtrip) {
    Protocol::FireShot msg;
    msg.x = 3;
    msg.y = 7;
    auto parsed = Protocol::from_json<Protocol::FireShot>(
        Protocol::to_json(msg));
    EXPECT_EQ(parsed.x, 3);
    EXPECT_EQ(parsed.y, 7);
    EXPECT_EQ(static_cast<int>(parsed.type),
              static_cast<int>(Protocol::FIRE_SHOT));
}

TEST(ProtocolTest, UseAbilityRoundtrip) {
    Protocol::UseAbility msg;
    msg.abilityType = 2; // BombingRun
    msg.x = 4;
    msg.y = 6;
    msg.orientation = 1; // Vertical
    auto parsed = Protocol::from_json<Protocol::UseAbility>(
        Protocol::to_json(msg));
    EXPECT_EQ(parsed.abilityType, 2);
    EXPECT_EQ(parsed.x, 4);
    EXPECT_EQ(parsed.y, 6);
    EXPECT_EQ(parsed.orientation, 1);
}

TEST(ProtocolTest, LobbyCodeRoundtrip) {
    Protocol::LobbyCode msg;
    msg.code = "123456";
    auto parsed = Protocol::from_json<Protocol::LobbyCode>(
        Protocol::to_json(msg));
    EXPECT_EQ(parsed.code, "123456");
}

TEST(ProtocolTest, LobbyJoinedRoundtrip) {
    Protocol::LobbyJoined msg;
    msg.playerIdx = 1;
    auto parsed = Protocol::from_json<Protocol::LobbyJoined>(
        Protocol::to_json(msg));
    EXPECT_EQ(parsed.playerIdx, 1);
}

TEST(ProtocolTest, LobbyErrorRoundtrip) {
    Protocol::LobbyError msg;
    msg.error = "Lobby not found";
    auto parsed = Protocol::from_json<Protocol::LobbyError>(
        Protocol::to_json(msg));
    EXPECT_EQ(parsed.error, "Lobby not found");
}

TEST(ProtocolTest, ServerErrorRoundtrip) {
    Protocol::ServerError msg;
    msg.error = "Bad message";
    auto parsed = Protocol::from_json<Protocol::ServerError>(
        Protocol::to_json(msg));
    EXPECT_EQ(parsed.error, "Bad message");
}

TEST(ProtocolTest, GameOverRoundtrip) {
    Protocol::GameOver msg;
    msg.result = Protocol::UserState::Victory;
    msg.message = "You win!";
    auto parsed = Protocol::from_json<Protocol::GameOver>(
        Protocol::to_json(msg));
    EXPECT_EQ(parsed.result, Protocol::UserState::Victory);
    EXPECT_EQ(parsed.message, "You win!");
}

TEST(ProtocolTest, PlaceShipsRoundtrip) {
    Protocol::PlaceShips msg;
    msg.ships = {
        Protocol::ShipPlacement{0, 0, 0, 0},
        Protocol::ShipPlacement{4, 5, 5, 1},
    };
    auto parsed = Protocol::from_json<Protocol::PlaceShips>(
        Protocol::to_json(msg));
    ASSERT_EQ(parsed.ships.size(), 2u);
    EXPECT_EQ(parsed.ships[0].typeID, 0);
    EXPECT_EQ(parsed.ships[0].x, 0);
    EXPECT_EQ(parsed.ships[0].y, 0);
    EXPECT_EQ(parsed.ships[0].orientation, 0);
    EXPECT_EQ(parsed.ships[1].typeID, 4);
    EXPECT_EQ(parsed.ships[1].x, 5);
    EXPECT_EQ(parsed.ships[1].y, 5);
    EXPECT_EQ(parsed.ships[1].orientation, 1);
}

TEST(ProtocolTest, StateUpdateRoundtrip) {
    Protocol::StateUpdate msg;
    msg.state = Protocol::UserState::YourTurn;
    msg.turnNumber = 42;
    msg.statusMessage = "test message";
    msg.yourBoard = {1, 2, 3};
    msg.enemyBoard = {4, 5, 6};
    msg.ability_charges = {1, 0, 3};
    msg.abilityLogs = {"log A", "log B"};
    msg.lastShooter = 1;
    msg.lastResult = 2;
    msg.lastAbilityType = 0;
    msg.lastAbilityX = 5;
    msg.lastAbilityY = 6;
    msg.lastAbilityResult = 1;

    auto parsed = Protocol::from_json<Protocol::StateUpdate>(
        Protocol::to_json(msg));

    EXPECT_EQ(parsed.state, Protocol::UserState::YourTurn);
    EXPECT_EQ(parsed.turnNumber, 42);
    EXPECT_EQ(parsed.statusMessage, "test message");
    EXPECT_EQ(parsed.yourBoard, (std::vector<int>{1, 2, 3}));
    EXPECT_EQ(parsed.enemyBoard, (std::vector<int>{4, 5, 6}));
    EXPECT_EQ(parsed.ability_charges, (std::vector<int>{1, 0, 3}));
    EXPECT_EQ(parsed.abilityLogs,
              (std::vector<std::string>{"log A", "log B"}));
    EXPECT_EQ(parsed.lastShooter, 1);
    EXPECT_EQ(parsed.lastResult, 2);
    EXPECT_EQ(parsed.lastAbilityType, 0);
    EXPECT_EQ(parsed.lastAbilityX, 5);
    EXPECT_EQ(parsed.lastAbilityY, 6);
    EXPECT_EQ(parsed.lastAbilityResult, 1);
}
