/**
 * @file ClientState.hpp
 * @brief Runtime state for the client UI and current match.
 */

#ifndef CLIENT_STATE_HPP
#define CLIENT_STATE_HPP

#include "controller/GameState.hpp"
#include "model/Board.hpp"
#include "model/Protocol.hpp"
#include "view/AppScene.hpp"
#include <optional>
#include <string>
#include <vector>

/**
 * @brief Snapshot of the client’s current application state.
 *
 * This state is updated by the app controller and read by the UI to drive
 * screens, lobby flow, match progression, and audio settings.
 */
struct ClientState {
    // --- Scene / app ---
    AppScene scene = AppScene::TitleScreen;                      ///< Current application scene.
    bool shouldExit = false;                                     ///< Request to exit the app loop.

    // --- Lobby ---
    LobbySubState lobbySubState = LobbySubState::Setup; ///< Current lobby UI panel.
    std::string lobbyCode;                              ///< Lobby code currently in use or generated.
    std::string lobbyError;                             ///< Last lobby-related error reported by the server.
    std::string localIPAddress;                         ///< Cached host IPv4 address shown in the lobby UI; only gets updated when a lobby view is shown

    // --- Game (server-authoritative) ---
    // yourBoard / enemyBoard are raw CellState values from StateUpdate.
    Protocol::UserState serverState = Protocol::UserState::None; ///< Current match phase.

    int turnNumber{-1};                                          ///<Turn number of the match
    std::string statusMessage;                                   ///< Human-readable status text displayed to the user.
    int boardSize = Board::DEFAULT_SIZE;                         ///< Width/height of both boards in the current match.
    std::vector<int> islandMask;                                 ///< Islands' position mask
    std::vector<int> yourBoard;                                  ///< Board state visible to the local player.
    std::vector<int> enemyBoard;                                 ///< Opponent board state visible to the local player.
    std::optional<Protocol::GameOver> gameOver;                  ///< Final match result, if the game is over.

    bool isBotMatch{false};                                      ///< true during a local match against the bot (abilities disabled)

    // --- Settings ---
    int musicVolume = 50;                                        ///< Music volume on a 0-100 scale.
    int sfxVolume = 50;                                          ///< Sound effect volume on a 0-100 scale.

    std::vector<int> abilityCharges;
    int localPlayerIdx{-1};   // set when LobbyJoined arrives
    int lastShooterSeen{-1};  // for SFX diffing
    int lastResultSeen{-1};
    int turnNumberSeen{-1};

    int lastShooter{-1};
    int lastAbilityType{-1};
    int lastAbilityX{-1};
    int lastAbilityY{-1};

    // --- Side Panel helper ---
    std::vector<std::string> abilityLogs;
};

#endif
