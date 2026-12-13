/**
 * @file GraphicalView.hpp
 * @brief Raylib-based graphical view for the Battleship client.
 */

#pragma once

#include "model/Board.hpp"
#include "model/Protocol.hpp"
#include "model/Ship.hpp"
#include "raylib.h"
#include "view/AppScene.hpp"
#include "view/IView.hpp"
#include <string>
#include <vector>

class AppController;
struct ClientState;

/**
 * @brief Concrete graphical UI implementation used for the main game application.
 */
class GraphicalView : public IView {
  public:
    /**
     * @brief Creates an uninitialized graphical view.
     */
    GraphicalView();

    /**
     * @brief Destroys the view.
     */
    ~GraphicalView() override = default;

    /**
     * @brief Stores the owning controller for callback access.
     * @param owner Controller that owns this view.
     */
    void setOwner(AppController* owner) { m_owner = owner; }

    /**
     * @brief Initializes the rendering layer and UI state.
     */
    void init() override;

    /**
     * @brief Renders the current screen based on the application state.
     * @param state Client state snapshot to draw.
     */
    void render(const ClientState& state) override;

    /**
     * @brief Checks whether the view requests program shutdown.
     * @return true if the window should close.
     */
    [[nodiscard]] bool shouldClose() const override;

    /**
     * @brief Closes any active rendering resources.
     */
    void close() override;

    /**
     * @brief Flag fleet placement for the UI
     * 
     */
    void resetPlacementUIFlag() { m_placementSent = false; }

  private:
    /**
     * @brief Toggles fullscreen mode.
     */
    void handleFullscreenToggle();

    /**
     * @brief Converts the current mouse position into virtual-view coordinates.
     * @return Mouse position mapped to the virtual resolution.
     */
    [[nodiscard]] Vector2 getVirtualMousePosition() const;

    /// Visual style of a button.
    enum class ButtonStyle { Primary, Secondary, Danger };

    /**
     * @brief Draws a button with hover styling.
     * @param bounds Button bounds in screen coordinates.
     * @param text Button label.
     * @param hovered Whether the mouse is currently over the button.
     * @param style Color scheme of the buttons
     */
    void drawButton(Rectangle bounds, const char* text, bool hovered, ButtonStyle style = ButtonStyle::Secondary);

    /**
     * @brief Handles text input for a UI field.
     * @param field Destination string being edited.
     * @param maxLen Maximum allowed length.
     */
    void handleTextInput(std::string& field, int maxLen);

    /**
     * @brief Plays the UI click sound.
     */
    void playClick();
    void playClickMenu();
    void playClickQuit();

    // scene renderers
    /**
     * @brief Renders the title screen.
     * @param state Current client state.
     */
    void renderTitleScreen(const ClientState& state);

    /**
     * @brief Renders the main menu screen.
     * @param state Current client state.
     */
    void renderMainMenu(const ClientState& state);

    /**
     * @brief Renders the lobby setup screen.
     * @param state Current client state.
     */
    void renderLobbySetup(const ClientState& state);

    /**
     * @brief Renders the lobby waiting screen.
     * @param state Current client state.
     */
    void renderLobbyWait(const ClientState& state);

    /**
     * @brief Renders the fleet placement screen.
     * @param state Current client state.
     */
    void renderPlacement(const ClientState& state);

    /**
     * @brief Renders the active match screen.
     * @param state Current client state.
     */
    void renderGame(const ClientState& state);

    /**
     * @brief Renders the post-game result screen.
     * @param state Current client state.
     */
    void renderGameOver(const ClientState& state);

    /**
     * @brief Renders both boards using the shared match layout.
     * @param state Current client state.
     * @param top Top edge of the boards.
     * @param revealEnemy Whether enemy ships should be visible.
     * @param homeX Receives the left board X position.
     * @param enemyX Receives the right board X position.
     */
    void renderBoards(const ClientState& state, int top, bool revealEnemy, Color enemyTitleColor, int& homeX, int& enemyX);

    // drawing helpers
    /**
     * @brief Renders the settings modal dialog.
     * @param state Current client state.
     */
    void renderSettingsModal(const ClientState& state);

    /**
     * @brief Renders the exit confirmation modal.
     */
    void renderExitConfirmModal();
    /**
     * @brief Renders the difficulty modal when starting a bot game
     */
    void renderDifficultyModal();

    /**
     * @brief Draws the board size selector and updates the selected board size.
     * @param centerX  Horizontal center of the selector.
     * @param y Top edge of the selector.
     * @param acceptInput Whether a click is accepted.
     */
    void drawBoardSizeSelector(float centerX, float y, bool acceptInput);

    /**
     * @brief Draws the settings trigger button.
     * @param x X position.
     * @param y Y position.
     */
    void drawSettingsTriggerButton(float x, float y);

    /**
     * @brief Draws an adjustable slider and returns its selected value.
     * @param bounds Slider bounds.
     * @param label Slider label.
     * @param currentValue Current value.
     * @param isDragging Whether the user is dragging the slider.
     * @return Selected value if the slider changed, otherwise std::nullopt.
     */
    std::optional<int> drawSlider(Rectangle bounds, const char* label, int currentValue, bool& isDragging);

    /**
     * @brief Draws a board grid from serialized cell data.
     * @param startX Left edge of the grid.
     * @param startY Top edge of the grid.
     * @param cells Board values to visualize.
     * @param n Width/height of the board.
     * @param hideShips Whether enemy ship positions should remain hidden.
     * @param isEnemy Whether this board belongs to the opponent.
     * @param rainbowActive Is the konami code active for this turn?
     */
    void drawGrid(int startX, int startY, const std::vector<int>& cells, int n, bool hideShips, bool isEnemy, bool rainbowActive = false);

    /**
     * @brief Draws a board instance using the model representation.
     * @param startX Left edge of the board.
     * @param startY Top edge of the board.
     * @param board Board to render.
     */
    void drawLocalBoard(int startX, int startY, const Board& board);

    /**
     * @brief Handles click interactions on the enemy board.
     * @param enemyStartX Left edge of the enemy board.
     * @param enemyStartY Top edge of the enemy board.
     * @param n Width/height of the board.
     * @param isBotMatch type of game; needed for the "nuke" easter egg
     */
    void handleBoardClicks(int enemyStartX, int enemyStartY, int n, const std::vector<int>& enemyBoard, bool isBotMatch);

    /**
     * @brief Resets the state used for placing ships.
     * @param boardSize width/height of the board.
     * @param islandMask Island position mask
     */
    void resetPlacementState(int boardSize, const std::vector<int>& islandMask);

    /**
     * @brief Randomizes the local player's fleet for placement.
     */
    void randomizeLocalFleet();

    // --- ABILITY UI STATE ---
    enum class AbilityMode { None, Sonar, Torpedo, BombingRun };
    AbilityMode m_abilityMode{AbilityMode::None};
    Orientation m_abilityOrientation{Orientation::Horizontal};

    // Helper to check if an ability is available based on server updates
    bool abilityAvailable(const ClientState& state, Protocol::AbilityType t) const;

    AppController* m_owner{nullptr};                                             ///< Owning app controller.

    // --- Konami code easter egg (main thread only) ---
    std::vector<int> m_konamiProgress; ///< Keys matched so far against the Konami sequence.
    bool m_rainbowActive{false};       ///< turnNumber for which the rainbow effect is active, -1 = inactive.

    /**
    * @brief Feeds the current frame's key presses into the Konami-code detector.
    * @param state Current client state -> needed to check the view
    */
    void updateKonamiCode(const ClientState& state);

    // --- "Nuke" easter egg: multiple clicks on the same already-shot cell in a bot match (main thread only) ---
    int m_nukeClickX{-1};            ///< Column of the cell currently being clicked, -1 = none tracked.
    int m_nukeClickY{-1};            ///< Row of the cell currently being clicked.
    int m_nukeClickCount{0};         ///< Consecutive clicks registered on (m_nukeClickX, m_nukeClickY).
    float m_nukeTriggerTime{-1.0f};  ///< GetTime() when the explosion started, -1 = inactive.

    /**
     * @brief Tracks repeated clicks on an already-shot cell during a bot match and triggers the nuke easter egg.
     * @param x Column of the clicked cell.
     * @param y Row of the clicked cell.
     * @param isBotMatch Whether the current match is local-vs-bot (required for the egg to arm).
     */
    void updateNukeEasterEgg(int x, int y, bool isBotMatch);

    /**
     * @brief Draws the oversized explosion animation and returns true while it should override the status message.
     * @param originX Screen-space X of the enemy grid's left edge.
     * @param originY Screen-space Y of the enemy grid's top edge.
     * @param cs Pixel size of one board cell.
     */
    bool renderNukeExplosion(int originX, int originY, int cs);

    // --- Settings (main thread only) ---
    bool m_showSettingsModal{false};                                             ///< Whether the settings modal is visible.
    bool m_draggingMusic{false};                                                 ///< Whether the music slider is actively dragged.
    bool m_draggingSFX{false};                                                   ///< Whether the SFX slider is actively dragged.
    bool m_showAbilityLogs{true};

    // --- Exit confirmation (main thread only) ---
    bool m_showExitConfirm{false};                                               ///< Whether the exit confirmation box is visible.

    // --- Bot difficulty selection (main thread only) ---
    bool m_showDifficultyModal{false};
    int m_selectedBoardSize{Board::DEFAULT_SIZE};                                ///<Board size chosen in the bot match
    bool m_selectedUseIslands{true};                                             ///< Boolean to select Islands generation
    bool m_difficultyModalJustOpened{false}; // ignore the click that opened the modal

    // --- Rules modal (main thread only) ---
    bool m_showRulesModal{false};
    // Renders the rules modal dialog.
    void renderRulesModal();
  

    // --- Lobby input (main thread only) ---
    bool m_isCreating{true};                                                     ///< Whether the user is creating a lobby.
    std::string m_ipInput{"127.0.0.1"};                                          ///< Default IP address entry.
    std::string m_codeInput;                                                     ///< Lobby code entry field.
    int m_activeInputField{0};                                                   ///< Currently focused input field index.

    // --- temporary state while placing ---
    Board m_localBoard;                                                          ///< Local placement preview board.
    std::vector<Protocol::ShipPlacement> m_pendingPlacements;                    ///< Pending placement list.
    Orientation m_placementOrientation{Orientation::Horizontal};                 ///< Current ship orientation.
    bool m_placementSent{false};                                                 ///< Whether the current placement has already been sent.

    // --- reset placement state when entering InGame ---
    AppScene m_prevScene{AppScene::TitleScreen};                                 ///< Previous app scene before entering game view.

    static constexpr int VIRTUAL_WIDTH = 1200;                                   ///< Base virtual width for UI scaling.
    static constexpr int VIRTUAL_HEIGHT = 700;                                   ///< Base virtual height for UI scaling.
    static constexpr int BOARD_PIXELS = 350;                                     ///< Grid width/height in pixels
    static constexpr int SUPERSAMPLE = 2;                                        ///< Render-target oversampling factor (anti-aliasing).
    [[nodiscard]] static int cellSize(int n) { return BOARD_PIXELS / n; }
    RenderTexture2D m_target{};                                                  ///< Render target used for resolution scaling.

    int m_windowedWidth{VIRTUAL_WIDTH};                                          ///< Current window width in windowed mode.
    int m_windowedHeight{VIRTUAL_HEIGHT};                                        ///< Current window height in windowed mode.
};
