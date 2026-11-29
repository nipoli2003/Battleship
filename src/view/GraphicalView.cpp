#include "view/GraphicalView.hpp"
#include "app/AppController.hpp"
#include "app/AudioManager.hpp"
#include "app/ClientState.hpp"
#include <algorithm>
#include <cmath>
#include <optional>
#include <random>
#include <string>
#include <thread>

// =====================================================================
//  Visual theme + small drawing toolkit (file-local)
// =====================================================================
namespace {

    // ---- palette -------------------------------------------------------
    constexpr Color COL_BG_TOP{8, 18, 32, 255};
    constexpr Color COL_BG_BOT{3, 8, 16, 255};
    constexpr Color COL_PANEL{15, 29, 45, 238};
    constexpr Color COL_PANEL_EDGE{44, 80, 110, 255};
    constexpr Color COL_ACCENT{64, 200, 255, 255};
    constexpr Color COL_TEXT{232, 240, 248, 255};
    constexpr Color COL_TEXT_DIM{125, 148, 170, 255};
    constexpr Color COL_GOOD{70, 220, 130, 255};
    constexpr Color COL_BAD{240, 80, 80, 255};
    constexpr Color COL_WARN{255, 190, 70, 255};
    constexpr Color COL_WATER_A{15, 38, 62, 255};
    constexpr Color COL_WATER_B{13, 33, 55, 255};
    constexpr Color COL_GRID{38, 76, 108, 255};
    constexpr Color COL_INPUT{8, 16, 28, 255};

    // ---- font ----------------------------------------------------------
    // If one of these files exists it is used, otherwise raylib's default font.
    // Drop any .ttf (e.g. Rajdhani, Orbitron, Exo 2) at one of these paths.
    Font g_font{};
    bool g_fontLoaded = false;

    Font uiFont() { 
        return g_fontLoaded ? g_font : GetFontDefault(); 
    }
    float spacingFor(float size) { 
        return g_fontLoaded ? size * 0.04f : size / 10.0f; 
    }

    float textW(const char* t, float size) {
        return MeasureTextEx(uiFont(), t, size, spacingFor(size)).x;
    }
    void drawT(const char* t, float x, float y, float size, Color c) {
        DrawTextEx(uiFont(), t, Vector2{x, y}, size, spacingFor(size), c);
    }
    void drawTC(const char* t, float cx, float y, float size, Color c) {
        drawT(t, cx - textW(t, size) / 2.0f, y, size, c);
    }
    void drawTR(const char* t, float rightX, float y, float size, Color c) {
        drawT(t, rightX - textW(t, size), y, size, c);
    }

    // Letter-spaced text (titles).
    float trackedWidth(const char* t, float size, float tracking) {
        float w = 0;
        for (const char* p = t; *p; ++p) {
            char s[2] = {*p, 0};
            w += textW(s, size) + tracking;
        }
        return w - tracking;
    }
    void drawTrackedC(const char* t, float cx, float y, float size, float tracking, Color c) {
        float x = cx - trackedWidth(t, size, tracking) / 2.0f;
        for (const char* p = t; *p; ++p) {
            char s[2] = {*p, 0};
            drawT(s, x, y, size, c);
            x += textW(s, size) + tracking;
        }
    }
    void drawTitleText(const char* t, float cx, float y, float size, float tracking, Color c) {
        drawTrackedC(t, cx + 0, y + 5, size, tracking, Color{0, 0, 0, 110});          // drop shadow
        drawTrackedC(t, cx + 0, y + 0, size, tracking, c);
    }

    // ---- shapes --------------------------------------------------------
    float roundnessFor(Rectangle r, float radius) {
        return std::clamp(2.0f * radius / std::max(1.0f, std::min(r.width, r.height)), 0.0f, 1.0f);
    }
    void fillRounded(Rectangle r, float radius, Color c) {
        DrawRectangleRounded(r, roundnessFor(r, radius), 10, c);
    }
    void strokeRounded(Rectangle r, float radius, float thick, Color c) {
        DrawRectangleRoundedLinesEx(r, roundnessFor(r, radius), 10, thick, c);
    }
    Color mixColor(Color a, Color b, float t) {
        auto m = [&](unsigned char x, unsigned char y) {
            return static_cast<unsigned char>(x + (y - x) * t);
        };
        return Color{m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), m(a.a, b.a)};
    }
    void tri(Vector2 a, Vector2 b, Vector2 c, Color col) {
        // raylib needs counter-clockwise winding (y-down screen space)
        float cr = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (cr > 0) std::swap(b, c);
        DrawTriangle(a, b, c, col);
    }

    void drawPanel(Rectangle r, float radius = 14.0f, Color fill = COL_PANEL, Color edge = COL_PANEL_EDGE) {
        fillRounded(Rectangle{r.x, r.y + 6, r.width, r.height}, radius, Color{0, 0, 0, 90}); // shadow
        fillRounded(r, radius, fill);
        strokeRounded(r, radius, 1.5f, edge);
    }

    void drawSpinner(Vector2 c, float r, float t, Color col) {
        DrawRing(c, r - 4.0f, r, 0, 360, 48, Fade(col, 0.18f));
        float a = std::fmod(t * 300.0f, 360.0f);
        DrawRing(c, r - 4.0f, r, a, a + 100.0f, 24, col);
    }

    void drawGear(Vector2 c, float r, Color col) {
        // 8 teeth
        for (int i = 0; i < 8; ++i) {
            const float w = r * 0.5f, h = r * 0.5f;
            DrawRectanglePro(Rectangle{c.x, c.y, w, h}, Vector2{w / 2.0f, r * 1.15f}, i * 45.0f, col);
        }
        DrawRing(c, r * 0.38f, r * 0.85f, 0, 360, 24, col);
    }

    // Simple warship silhouette, bow facing right. (x, waterY) = stern at waterline.
    void drawWarship(float x, float waterY, float s, Color col) {
        auto R = [&](float rx, float ry, float rw, float rh) {
            DrawRectangleRec(Rectangle{x + rx * s, waterY + ry * s, rw * s, rh * s}, col);
        };
        auto P = [&](float px, float py) { return Vector2{x + px * s, waterY + py * s}; };
        // hull
        tri(P(0, -16), P(185, -16), P(165, 10), col);
        tri(P(0, -16), P(165, 10), P(14, 10), col);
        tri(P(185, -16), P(222, -30), P(165, 10), col);
        // superstructure
        R(70, -36, 56, 20);
        R(88, -54, 24, 18);
        R(128, -46, 14, 30);
        R(98, -82, 3, 28);
        // turrets + barrels
        R(26, -25, 24, 9);
        R(150, -25, 24, 9);
        R(172, -22, 26, 3);
        R(2, -22, 26, 3);
    }

    // Aircraft carrier silhouette, bow facing right. (x, waterY) = stern at waterline.
    void drawCarrier(float x, float waterY, float s, Color col) {
        auto R = [&](float rx, float ry, float rw, float rh) {
            DrawRectangleRec(Rectangle{x + rx * s, waterY + ry * s, rw * s, rh * s}, col);
        };
        auto P = [&](float px, float py) { return Vector2{x + px * s, waterY + py * s}; };
        // lower hull + clean tapered bow wedge
        tri(P(12, -16), P(235, -16), P(215, 10), col);
        tri(P(12, -16), P(215, 10), P(24, 10), col);
        tri(P(235, -16), P(272, -24), P(215, 10), col);
        // continuous flight deck
        R(0, -24, 272, 8);
        // control island + radar mast
        R(145, -44, 34, 20);
        R(152, -56, 18, 12);
        R(160, -76, 3, 20);
        R(154, -70, 15, 2);
    }

    // Submarine silhouette, bow facing right. (x, waterY) = stern at waterline.
    void drawSubmarine(float x, float waterY, float s, Color col) {
        auto R = [&](float rx, float ry, float rw, float rh) {
            DrawRectangleRec(Rectangle{x + rx * s, waterY + ry * s, rw * s, rh * s}, col);
        };
        auto P = [&](float px, float py) { return Vector2{x + px * s, waterY + py * s}; };
        // streamlined hull + rounded bow/stern
        R(14, -13, 122, 23);
        DrawCircleV(P(14, 0), 13.0f * s, col);
        DrawCircleV(P(136, -1), 12.0f * s, col);
        // tail fin
        tri(P(4, -12), P(16, -24), P(22, -12), col);
        // conning tower (sail) + diving plane + periscopes
        R(66, -34, 28, 21);
        R(63, -26, 34, 3);
        R(78, -48, 2, 14);
        R(84, -44, 2, 10);
    }

    /**
     * @brief Custom rendering function for ocean art with 3 different types of ships subject to a bobbing effect in the waves
     * 
     * @param t follows in-game time to draw each frame
     * @param W Virtual width
     * @param H Virtual height
     * @param ship Boolean to choose if the game needs to render the ships on the background 
     * @param title Boolean to choose if we are NOT IN the main title screen (true -> in Main Title, false -> else)
     */
    void drawOcean(float t, int W, int H, bool ship, bool calm) {
        DrawRectangleGradientV(0, 0, W, H, COL_BG_TOP, COL_BG_BOT);

        // Aligned directly with the decorative diamond under the title (y = 279)
        const Vector2 radarCenter{W * 0.5f, 279.0f};

        // soft glow aligned with radar center
        for (int i = 0; i < 6; ++i)
            DrawCircleV(radarCenter, 470.0f - i * 70.0f, Fade(COL_ACCENT, 0.012f));

        const float seaY = H * 0.62f;

        // Draw radar
        if (!calm) {
            // radar rings + sweep
            for (int i = 1; i <= 3; ++i)
                DrawRing(radarCenter, 150.0f * i - 1.0f, 150.0f * i, 0, 360, 96, Fade(COL_ACCENT, 0.05f));
            
            float a = t * 0.7f;
            float leadDeg = a * DEG2RAD;
            auto radarEnd = Vector2{radarCenter.x + std::cos(a) * 450.0f, radarCenter.y + std::sin(a) * 450.0f};

            DrawCircleSector(radarCenter, 450.f, leadDeg - 20.0f, leadDeg, 24, Fade(COL_ACCENT, 0.035f));
            DrawLineEx(radarCenter, radarEnd, 4.5f, Fade(COL_ACCENT, 0.11f));
        }

        if (ship) {
            const float speed = 52.0f;
            const float loopW = static_cast<float>(W)+ 1750.0f;
            auto wrapX = [&](float offset) { return std::fmod(t * speed + offset, loopW); };

            // Unequal spacing across the horizon:
            // 1. Submarine (far ahead)
            float bobSub = std::sin(t * 2.1f + 1.2f) * 2.2f;
            drawSubmarine(wrapX(1210.0f), seaY + 7.0f + bobSub, 0.90f, Color{22, 42, 60, 255});

            // 2. Battleship (mid-pack)
            float bobShip = std::sin(t * 1.6f) * 3.0f;
            drawWarship(wrapX(520.0f), seaY + 6.0f + bobShip, 0.95f, Color{26, 48, 68, 255});

            // 3. Aircraft Carrier (trailing behind with a wider gap)
            float bobCar = std::sin(t * 1.3f + 2.4f) * 2.5f;
            drawCarrier(wrapX(0.0f), seaY + 6.0f + bobCar, 0.92f, Color{20, 39, 56, 255});
        }

        // sea body (also hides the ship's keel)
        DrawRectangleGradientV(0, static_cast<int>(seaY), W, H - static_cast<int>(seaY), Color{14, 52, 84, 235}, Color{4, 12, 24, 255});

        // number of waves 
        const int layers = (calm ? 2 : 4);
        for (int l = 0; l < layers; l++) {
            float baseY = seaY + l * 52.0f;
            float amp = 5.0f + l * 3.0f;
            float sp = 0.9f + l * 0.35f;

            Vector2 prev{0, baseY};
            for (int x = 0; x <= W; x += 12) {
                float y = baseY + std::sin(x * 0.012f + t * sp + l * 1.7f) * amp + std::sin(x * 0.027f - t * 0.8f) * amp * 0.4f;
                Vector2 cur{static_cast<float>(x), y};
                if (x > 0) {
                    DrawLineEx(prev, cur, 2.0f, Fade(COL_ACCENT, 0.06f + 0.03f * l));
                }

                prev = cur;
            }
        }
    }

    void drawInputBox(Rectangle b, const std::string& text, bool active, const char* placeholder) {
        const float fs = 20.0f;
        const float ty = b.y + (b.height - fs) / 2.0f;
        float thick = (active ? 2.0f : 1.5f);
        Color col = (active ? COL_ACCENT : COL_PANEL_EDGE);

        fillRounded(b, 8, COL_INPUT);
        strokeRounded(b, 8, thick, col);
        if (text.empty() && placeholder) drawT(placeholder, b.x + 14, ty, fs, Fade(COL_TEXT_DIM, 0.6f));
        else drawT(text.c_str(), b.x + 14, ty, fs, COL_TEXT);

        if (active && std::fmod(GetTime(), 1.0) < 0.55) {
            float cx = b.x + 14 + (text.empty() ? 0.0f : textW(text.c_str(), fs)) + 3.0f;
            auto rec = Rectangle{cx, b.y + 9, 2, b.height - 18};
            DrawRectangleRec(rec, COL_ACCENT);
        }
    }

    // Mouse -> board cell, with correct handling of negative offsets.
    bool cellAt(Vector2 m, int ox, int oy, int cell, int size, int& cx, int& cy) {
        int x = static_cast<int>(std::floor((m.x - ox) / cell));
        int y = static_cast<int>(std::floor((m.y - oy) / cell));
        if (x < 0 || y < 0 || x >= cell || y >= cell) return false;
        else {
            cx = x;
            cy = y;
            return true;
        }
    }
} // namespace

GraphicalView::GraphicalView() = default;

void GraphicalView::init() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    SetTraceLogLevel(LOG_WARNING);
    InitWindow(m_windowedWidth, m_windowedHeight, "Battleship - Naval Combat");
    SetWindowMinSize(960, 540);
    SetTargetFPS(60);
    m_target = LoadRenderTexture(VIRTUAL_WIDTH, VIRTUAL_HEIGHT);
    SetTextureFilter(m_target.texture, TEXTURE_FILTER_BILINEAR);
}

bool GraphicalView::shouldClose() const {
    return WindowShouldClose();
}

void GraphicalView::close() {
    // if present, unload font
    if (g_fontLoaded) {
        UnloadFont(g_font);
        g_fontLoaded = false;
    }

    UnloadRenderTexture(m_target);
    CloseWindow();
}

void GraphicalView::playClick() {
    AudioManager::instance().playSFX(SoundEffect::ButtonClick);
}

void GraphicalView::playClickMenu() {
    AudioManager::instance().playSFX(SoundEffect::ButtonClickBack);
}

void GraphicalView::playClickQuit() {
    AudioManager::instance().playSFX(SoundEffect::ButtonClickQuit);
}

// ------------------------------------------------------------------ helpers

void GraphicalView::handleFullscreenToggle() {
    if (IsKeyPressed(KEY_F) || IsKeyPressed(KEY_F11))
        ToggleFullscreen();
}

Vector2 GraphicalView::getVirtualMousePosition() const {
    Vector2 raw = GetMousePosition();
    float scale = std::min((float)GetScreenWidth() / VIRTUAL_WIDTH,
                           (float)GetScreenHeight() / VIRTUAL_HEIGHT);
    float ox = (GetScreenWidth() - VIRTUAL_WIDTH * scale) * 0.5f;
    float oy = (GetScreenHeight() - VIRTUAL_HEIGHT * scale) * 0.5f;
    return {
        std::clamp((raw.x - ox) / scale, 0.f, (float)VIRTUAL_WIDTH),
        std::clamp((raw.y - oy) / scale, 0.f, (float)VIRTUAL_HEIGHT)};
}

void GraphicalView::drawButton(Rectangle b, const char* text, bool hovered, ButtonStyle style) {
    Color base, hover, edge;
    switch (style) {
        case ButtonStyle::Primary:
            base = Color{20, 100, 140, 255};
            hover = Color{32, 146, 196, 255};
            edge = COL_ACCENT;
            break;
        case ButtonStyle::Secondary:
            base = Color{128, 34, 40, 255};
            hover = Color{190, 48, 56, 255};
            edge = COL_BAD;
            break;
        default:
            base = Color{22, 42, 62, 255};
            hover = Color{36, 66, 94, 255};
            edge = COL_PANEL_EDGE;
            break;
    }

    Rectangle r = b;
    if (hovered) r.y -= 1.0f;

    fillRounded(Rectangle{b.x, b.y + 4, b.width, b.height}, 10, Color{0, 0, 0, 100});
    fillRounded(r, 10, hovered ? hover : base);
    fillRounded(Rectangle{r.x + 2, r.y - 4, r.width - 4, r.height * 0.045f}, 8, Fade(WHITE, hovered ? 0.10f : 0.045f));

    Color edgeC = hovered ? mixColor(edge, WHITE, 0.045f) : (style == ButtonStyle::Secondary ? edge : Fade(edge, 0.8f));
    strokeRounded(r, 10, hovered ? 2.0f : 1.5f, edgeC);

    float fs = (b.height < 40.0f) ? 17.0f : 20.0f;
    drawTC(text, r.x + r.width / 2.0f, r.y + (r.height - fs) / 2.0f, fs, COL_TEXT);
}

void GraphicalView::handleTextInput(std::string& field, int maxLen) {
    int c;
    while ((c = GetCharPressed()) != 0)
        if ((int)field.size() < maxLen && c >= 32 && c < 127)
            field += (char)c;
    if (IsKeyPressed(KEY_BACKSPACE) && !field.empty())
        field.pop_back();
}

std::optional<int> GraphicalView::drawSlider(Rectangle bounds, const char* label, int currentValue, bool& isDragging) {
    Vector2 mouse = getVirtualMousePosition();
    const float knobRadius = bounds.height * 0.75f;
    
    Rectangle hitArea{bounds.x - knobRadius, bounds.y - 5.0f, bounds.width + 2.0f * knobRadius, bounds.height + 10.0f};
    if (CheckCollisionPointRec(mouse, hitArea) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        isDragging = true;

    int displayValue = currentValue;
    if (isDragging) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            float normalized = std::clamp((mouse.x - bounds.x) / bounds.width, 0.0f, 1.0f);
            displayValue = static_cast<int>(normalized * 100.0f);
        } else {
            isDragging = false;
        }
    }

    DrawText(label, bounds.x, bounds.y - 22, 18, RAYWHITE);
    std::string valStr = std::to_string(currentValue) + "%";
    DrawText(valStr.c_str(), bounds.x + bounds.width - MeasureText(valStr.c_str(), 18), bounds.y - 22, 18, SKYBLUE);

    Rectangle track = bounds;
    DrawRectangleRounded(track, 0.4f, 4, Color{30, 45, 60, 255});
    DrawRectangleRoundedLines(track, 0.4f, 4, DARKGRAY);

    float fillWidth = (static_cast<float>(currentValue) / 100.0f) * bounds.width;
    Rectangle filledTrack{bounds.x, bounds.y, fillWidth, bounds.height};
    DrawRectangleRounded(filledTrack, 0.4f, 4, SKYBLUE);

    Vector2 knobCenter{bounds.x + fillWidth, bounds.y + bounds.height / 2.0f};
    bool knobHovered = CheckCollisionPointCircle(mouse, knobCenter, knobRadius);

    DrawCircleV(knobCenter, knobRadius, (isDragging || knobHovered) ? WHITE : LIGHTGRAY);
    DrawCircleLines(knobCenter.x, knobCenter.y, knobRadius, DARKBLUE);

    if(displayValue != currentValue)
        return displayValue;
    return std::nullopt;
}

void GraphicalView::drawSettingsTriggerButton(float x, float y) {
    Vector2 mouse = getVirtualMousePosition();
    Rectangle cogBounds{x, y, 130.0f, 30.0f};
    bool hovered = CheckCollisionPointRec(mouse, cogBounds);

    DrawCircle(cogBounds.x + 12.0f, cogBounds.y + 15.0f, 9.0f, hovered ? SKYBLUE : LIGHTGRAY);
    DrawCircle(cogBounds.x + 12.0f, cogBounds.y + 15.0f, 4.0f, Color{15, 25, 35, 255});
    DrawText("Settings", cogBounds.x + 28.0f, cogBounds.y + 6.0f, 18, hovered ? SKYBLUE : LIGHTGRAY);

    if (hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        playClick();
        m_showSettingsModal = true;
    }
}

void GraphicalView::renderSettingsModal(const ClientState& state) {
    Vector2 mouse = getVirtualMousePosition();

    DrawRectangle(0, 0, VIRTUAL_WIDTH, VIRTUAL_HEIGHT, Color{0, 0, 0, 190});

    float modalW = 460.0f;
    float modalH = 340.0f;
    float modalX = (VIRTUAL_WIDTH - modalW) / 2.0f;
    float modalY = (VIRTUAL_HEIGHT - modalH) / 2.0f;
    Rectangle modalRec{modalX, modalY, modalW, modalH};

    DrawRectangleRec(modalRec, Color{20, 32, 45, 255});
    DrawRectangleLinesEx(modalRec, 2, SKYBLUE);

    const char* header = "AUDIO & SETTINGS";
    int headerSize = 24;
    DrawText(header, modalX + (modalW - MeasureText(header, headerSize)) / 2.0f, modalY + 25.0f, headerSize, RAYWHITE);



    Rectangle musicSliderRec{modalX + 40.0f, modalY + 105.0f, modalW - 80.0f, 12.0f};
    if (auto newVol = drawSlider(musicSliderRec, "Music Volume", state.musicVolume, m_draggingMusic)) {
        if(m_owner) m_owner->setMusicVolume(*newVol);
    }

    Rectangle sfxSliderRec{modalX + 40.0f, modalY + 175.0f, modalW - 80.0f, 12.0f};
    if (auto newVol = drawSlider(sfxSliderRec, "SFX Volume", state.sfxVolume, m_draggingSFX)) {
        if(m_owner) m_owner->setSFXVolume(*newVol);
    }

    Rectangle btnClose{modalX + (modalW - 160.0f) / 2.0f, modalY + modalH - 65.0f, 160.0f, 40.0f};
    bool hovClose = CheckCollisionPointRec(mouse, btnClose);
    drawButton(btnClose, "Close", hovClose);

    if ((hovClose && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))) {
        playClickQuit();
        m_showSettingsModal = false;
        m_draggingMusic = false;
        m_draggingSFX = false;
    }
}

void GraphicalView::renderExitConfirmModal() {
    Vector2 mouse = getVirtualMousePosition();

    DrawRectangle(0, 0, VIRTUAL_WIDTH, VIRTUAL_HEIGHT, Color{0, 0, 0, 190});

    float modalW = 460.0f;
    float modalH = 200.0f;
    float modalX = (VIRTUAL_WIDTH - modalW) / 2.0f;
    float modalY = (VIRTUAL_HEIGHT - modalH) / 2.0f;
    Rectangle modalRec{modalX, modalY, modalW, modalH};

    DrawRectangleRec(modalRec, Color{20, 32, 45, 255});
    DrawRectangleLinesEx(modalRec, 2, SKYBLUE);

    const char* question = "Are you sure you want to quit?";
    int questionSize = 24;
    DrawText(question, modalX + (modalW - MeasureText(question, questionSize)) / 2.0f, modalY + 40.0f, questionSize, RAYWHITE);

    float btnW = 140.0f, btnH = 40.0f, gap = 30.0f;
    float btnY = modalY + modalH - 70.0f;
    Rectangle btnYes{modalX + modalW / 2.0f - btnW - gap / 2.0f, btnY, btnW, btnH};
    Rectangle btnNo{modalX + modalW / 2.0f + gap / 2.0f, btnY, btnW, btnH};

    bool hovYes = CheckCollisionPointRec(mouse, btnYes);
    bool hovNo = CheckCollisionPointRec(mouse, btnNo);

    // Yes: red
    DrawRectangleRec(btnYes, hovYes ? Color{200, 50, 50, 255} : Color{150, 30, 30, 255});
    DrawRectangleLinesEx(btnYes, 2, RED);
    DrawText("Yes", btnYes.x + (btnW - MeasureText("Yes", 20)) / 2.0f, btnYes.y + (btnH - 20) / 2.0f, 20, RAYWHITE);

    // No: white
    DrawRectangleRec(btnNo, hovNo ? WHITE : RAYWHITE);
    DrawRectangleLinesEx(btnNo, 2, LIGHTGRAY);
    DrawText("No", btnNo.x + (btnW - MeasureText("No", 20)) / 2.0f, btnNo.y + (btnH - 20) / 2.0f, 20, BLACK);

    if (hovYes && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        playClick();
        m_showExitConfirm = false;
        if (m_owner) m_owner->resetToMenu();
    } else if ((hovNo && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) || IsKeyPressed(KEY_ESCAPE)) {
        playClick();
        m_showExitConfirm = false;
    }
}

void GraphicalView::renderRulesModal() {
    DrawRectangle(0, 0, VIRTUAL_WIDTH, VIRTUAL_HEIGHT, Color{0, 0, 0, 190});
    Rectangle r{150, 60, 900, 580};
    DrawRectangleRec(r, Color{20, 32, 45, 255});
    DrawRectangleLinesEx(r, 2, SKYBLUE);

    static const char* lines[] = {
        "RULES",
        "- Place 5 ships: Carrier(5) Battleship(4) Cruiser(3) Submarine(3) Destroyer(2).",
        "- Click the enemy grid to fire. Hit = fire again, Miss = opponent's turn.",
        "- Sink the whole enemy fleet to win.",
        "",
        "TACTICAL ABILITIES (using one ends your turn; lost if its ship is sunk)",
        "- Sonar (Destroyer, 1x): counts ships in a 3x3 area.",
        "- Torpedo (Submarine, 1x): runs along a row/column, stops at first ship. R rotates.",
        "- Bombing Run (Carrier, 3x): hits 3 cells in a line.",
    };
    float y = r.y + 30;
    for (const char* l : lines) {
        DrawText(l, (int)r.x + 30, (int)y, 20, RAYWHITE);
        y += 40;
    }

    Rectangle btnClose{r.x + (r.width - 160) / 2, r.y + r.height - 65, 160, 40};
    bool hov = CheckCollisionPointRec(getVirtualMousePosition(), btnClose);
    drawButton(btnClose, "Close", hov);
    if ((hov && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) || IsKeyPressed(KEY_ESCAPE)) {
        playClickQuit();
        m_showRulesModal = false;
    }
}

void GraphicalView::renderDifficultyModal() {
    Vector2 mouse = getVirtualMousePosition();

    // the click that opened the modal must not also press a button inside it
    const bool acceptInput = !m_difficultyModalJustOpened;
    m_difficultyModalJustOpened = false;

    DrawRectangle(0, 0, VIRTUAL_WIDTH, VIRTUAL_HEIGHT, Color{0, 0, 0, 190});

    float modalW = 640.0f;
    float modalH = 280.0f;
    float modalX = (VIRTUAL_WIDTH - modalW) / 2.0f;
    float modalY = (VIRTUAL_HEIGHT - modalH) / 2.0f;
    Rectangle modalRec{modalX, modalY, modalW, modalH};

    DrawRectangleRec(modalRec, Color{20, 32, 45, 255});
    DrawRectangleLinesEx(modalRec, 2, SKYBLUE);

    const char* title = "Select difficulty";
    int titleSize = 28;
    DrawText(title, (int)(modalX + (modalW - MeasureText(title, titleSize)) / 2.0f), (int)(modalY + 30.0f), titleSize, RAYWHITE);

    const char* labels[3] = {"Easy", "Medium", "Hard"};
    const BotDifficulty levels[3] = {BotDifficulty::Easy, BotDifficulty::Medium, BotDifficulty::Hard};
    float btnW = 170.0f, btnH = 70.0f, gap = 25.0f;
    float rowW = 3 * btnW + 2 * gap;
    float rowX = modalX + (modalW - rowW) / 2.0f;
    float rowY = modalY + 90.0f;

    for (int i = 0; i < 3; ++i) {
        Rectangle btn{rowX + i * (btnW + gap), rowY, btnW, btnH};
        bool hov = CheckCollisionPointRec(mouse, btn);
        drawButton(btn, labels[i], hov);
        if (acceptInput && hov && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            playClick();
            m_showDifficultyModal = false;
            if (m_owner)
                m_owner->startLocalBotMatch(levels[i]);
            return;
        }
    }

    Rectangle btnBack{modalX + (modalW - 140.0f) / 2.0f, modalY + modalH - 70.0f, 140.0f, 40.0f};
    bool hovBack = CheckCollisionPointRec(mouse, btnBack);
    drawButton(btnBack, "Back", hovBack);
    if (acceptInput && ((hovBack && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) || IsKeyPressed(KEY_ESCAPE))) {
        playClick();
        m_showDifficultyModal = false;
    }
}

void GraphicalView::resetPlacementState() {
    m_localBoard.reset();
    m_pendingPlacements.clear();
    m_placementOrientation = Orientation::Horizontal;
    m_placementSent = false;
}

bool GraphicalView::abilityAvailable(const ClientState& state, Protocol::AbilityType t) const {
    int idx = static_cast<int>(t);
    if (idx < 0 || idx >= static_cast<int>(state.abilityCharges.size())) return false;
    if (state.abilityCharges[idx] <= 0) return false;

    // Check if the required ship is still alive on the board
    ShipType requiredShip;
    CellState requiredCell;
    
    if (t == Protocol::AbilityType::Sonar) {
        requiredShip = ShipType::Destroyer;
        requiredCell = CellState::Destroyer;
    } else if (t == Protocol::AbilityType::Torpedo) {
        requiredShip = ShipType::Submarine;
        requiredCell = CellState::Submarine;
    } else if (t == Protocol::AbilityType::BombingRun) {
        requiredShip = ShipType::Carrier;
        requiredCell = CellState::Carrier;
    } else {
        return true;
    }

    // If the ship is still present as a ship type, it's alive.
    for (int val : state.yourBoard) {
        if (val == static_cast<int>(requiredCell)) return true;
    }
    return false;
}

void GraphicalView::render(const ClientState& state) {
    handleFullscreenToggle();

    // Reset UI placement state on scene entry.
    if (state.scene == AppScene::InGame && m_prevScene != AppScene::InGame) {
        resetPlacementState();
    }
    m_prevScene = state.scene;

    // Don't leave the quit popup open if we've left the game (e.g. opponent disconnected).
    if (state.scene != AppScene::InGame)
        m_showExitConfirm = false;

    // The difficulty popup only belongs to the main menu.
    if (state.scene != AppScene::MainMenu)
        m_showDifficultyModal = false;

    BeginTextureMode(m_target);
    ClearBackground(Color{15, 25, 35, 255});

    switch (state.scene) {
    case AppScene::TitleScreen:
        renderTitleScreen(state);
        break;
    case AppScene::MainMenu:
        renderMainMenu(state);
        break;
    case AppScene::OnlineLobbyWait: {
        if (state.lobbySubState == LobbySubState::Setup)
            renderLobbySetup(state);
        else
            renderLobbyWait(state);
        break;
    }
    case AppScene::InGame: {
        const auto s = state.serverState;
        if (s == Protocol::UserState::Victory || s == Protocol::UserState::Defeat)
            renderGameOver(state);
        else if (s == Protocol::UserState::None || s == Protocol::UserState::PlacementPhase)
            renderPlacement(state);
        else
            renderGame(state);
        break;
    }
    }

    if (m_showSettingsModal) {
        renderSettingsModal(state);
    }

    if (m_showExitConfirm) {
        renderExitConfirmModal();
    }

    if (m_showDifficultyModal) {
        renderDifficultyModal();
    }

    EndTextureMode();

    BeginDrawing();
    ClearBackground(BLACK);

    float scale = std::min(static_cast<float>(GetScreenWidth()) / VIRTUAL_WIDTH,
                           static_cast<float>(GetScreenHeight()) / VIRTUAL_HEIGHT);

    Rectangle srcRec{
        0.0f, 0.0f,
        static_cast<float>(m_target.texture.width),
        -static_cast<float>(m_target.texture.height)
    };

    Rectangle destRec{
        (GetScreenWidth() - (VIRTUAL_WIDTH * scale)) * 0.5f,
        (GetScreenHeight() - (VIRTUAL_HEIGHT * scale)) * 0.5f,
        VIRTUAL_WIDTH * scale,
        VIRTUAL_HEIGHT * scale};

    DrawTexturePro(m_target.texture, srcRec, destRec, Vector2{0.0f, 0.0f}, 0.0f, WHITE);
    EndDrawing();
}

// ------------------------------------------------------------------ Menu section renderers

void GraphicalView::renderTitleScreen(const ClientState& state) {
    Vector2 mouse = getVirtualMousePosition();
    float time = static_cast<float>(GetTime());

    DrawRectangleGradientV(0, 0, VIRTUAL_WIDTH, VIRTUAL_HEIGHT,
                           Color{10, 20, 32, 255}, Color{5, 10, 18, 255});
    for (int y = 200; y < VIRTUAL_HEIGHT - 80; y += 40) {
        DrawLine(0, y, VIRTUAL_WIDTH, y, Color{25, 45, 65, 80});
    }

    const char* subtitle = "* * *   CLASH OF THE DREADNOUGHTS   * * *";
    int subSize = 20;
    DrawText(subtitle, (VIRTUAL_WIDTH - MeasureText(subtitle, subSize)) / 2, 190, subSize, SKYBLUE);

    const char* title = "B A T T L E S H I P";
    int titleSize = 58;
    int titleW = MeasureText(title, titleSize);
    int titleBoxW = titleW + 60;
    int titleBoxH = 90;
    int titleBoxX = (VIRTUAL_WIDTH - titleBoxW) / 2;
    int titleBoxY = 240;

    DrawRectangle(titleBoxX, titleBoxY, titleBoxW, titleBoxH, Color{18, 30, 44, 230});
    DrawRectangleLinesEx(Rectangle{static_cast<float>(titleBoxX), static_cast<float>(titleBoxY),
                                   static_cast<float>(titleBoxW), static_cast<float>(titleBoxH)},
                         2, SKYBLUE);
    DrawText(title, (VIRTUAL_WIDTH - titleW) / 2, titleBoxY + 16, titleSize, RAYWHITE);

    float pulseAlpha = 0.35f + 0.65f * (0.5f * (std::sin(time * 3.5f) + 1.0f));
    const char* prompt = "[ PRESS ANY BUTTON TO PLAY ]";
    int promptSize = 24;
    Color promptColor = Fade(RAYWHITE, pulseAlpha);
    DrawText(prompt, (VIRTUAL_WIDTH - MeasureText(prompt, promptSize)) / 2, 420, promptSize, promptColor);

    Rectangle cogBounds{40.0f, static_cast<float>(VIRTUAL_HEIGHT - 65), 140.0f, 32.0f};
    bool cogHover = CheckCollisionPointRec(mouse, cogBounds);

    DrawText("[F / F11: Fullscreen]", 40, VIRTUAL_HEIGHT - 32, 16, DARKGRAY);
    const char* version = "Version 1.0";
    DrawText(version, VIRTUAL_WIDTH - MeasureText(version, 16) - 40, VIRTUAL_HEIGHT - 32, 16, DARKGRAY);

    bool keyPressed = (GetKeyPressed() > 0) && !IsKeyPressed(KEY_F) && !IsKeyPressed(KEY_F11);
    bool mouseClicked = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !cogHover;


    if (!m_showSettingsModal && (keyPressed || mouseClicked)) {
        if (m_owner) m_owner->goToMenu();
    }
}

void GraphicalView::renderMainMenu(const ClientState& state) {
    const char* title = "BATTLESHIP";
    DrawText(title, (VIRTUAL_WIDTH - MeasureText(title, 96)) / 2, VIRTUAL_HEIGHT / 4, 96, SKYBLUE);

    Vector2 mouse = getVirtualMousePosition();
    float bw = 280.f, bh = 50.f, bx = (VIRTUAL_WIDTH - bw) / 2.f;
    float by = VIRTUAL_HEIGHT / 2.f - 60.f;

    Rectangle btnCreate{bx, by, bw, bh};
    bool hovCreate = !m_showSettingsModal && !m_showDifficultyModal && !m_showRulesModal && CheckCollisionPointRec(mouse, btnCreate);
    drawButton(btnCreate, "Create Lobby", hovCreate);
    if (hovCreate && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        playClick();
        m_isCreating = true;
        m_codeInput.clear();
        if (m_owner) m_owner->openLobbySetup();
    }

    Rectangle btnJoin{bx, by + 65.f, bw, bh};
    bool hovJoin = !m_showSettingsModal && !m_showDifficultyModal && !m_showRulesModal && CheckCollisionPointRec(mouse, btnJoin);
    drawButton(btnJoin, "Join Lobby", hovJoin);
    if (hovJoin && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        playClick();
        m_isCreating = false;
        m_codeInput.clear();
        if (m_owner) m_owner->openLobbySetup();
    }

    Rectangle btnBot{bx, by + 130.f, bw, bh};
    bool hovBot = !m_showSettingsModal && !m_showDifficultyModal && !m_showRulesModal && CheckCollisionPointRec(mouse, btnBot);
    drawButton(btnBot, "Play vs Bot", hovBot);
    if (hovBot && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        playClick();
        m_showDifficultyModal = true;
        m_difficultyModalJustOpened = true;
    }

    

    Rectangle btnExit{(VIRTUAL_WIDTH - bw) / 2.0f, by + 195.0f, bw, bh};
    bool hovExit = !m_showSettingsModal && !m_showDifficultyModal && !m_showRulesModal && CheckCollisionPointRec(mouse, btnExit);
    drawButton(btnExit, "Exit Game", hovExit);
    if (hovExit && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (m_owner) m_owner->requestExit();
    }

    if (!m_showSettingsModal && !m_showDifficultyModal && !m_showRulesModal) {
    drawSettingsTriggerButton(40.0f, VIRTUAL_HEIGHT - 65.0f);

    // "How to Play" link, same style as Settings, placed to its right
    Rectangle rulesBounds{180.0f, VIRTUAL_HEIGHT - 65.0f, 140.0f, 30.0f};
    bool hovRules = CheckCollisionPointRec(mouse, rulesBounds);
    Color c = hovRules ? SKYBLUE : LIGHTGRAY;
    DrawCircleLines(rulesBounds.x + 12.0f, rulesBounds.y + 15.0f, 9.0f, c);
    DrawText("?", rulesBounds.x + 8.0f, rulesBounds.y + 7.0f, 16, c);
    DrawText("How to Play", rulesBounds.x + 28.0f, rulesBounds.y + 6.0f, 18, c);
    if (hovRules && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        playClick();
        m_showRulesModal = true;
    }
}
if (m_showRulesModal) renderRulesModal();

    if (!m_showSettingsModal && !m_showDifficultyModal && !m_showRulesModal ) {
        drawSettingsTriggerButton(40.0f, VIRTUAL_HEIGHT - 65.0f);
    }
    if (m_showRulesModal) renderRulesModal();
}

void GraphicalView::renderLobbySetup(const ClientState& state) {
    const char* heading = m_isCreating ? "CREATE LOBBY" : "JOIN LOBBY";
    DrawText(heading, (VIRTUAL_WIDTH - MeasureText(heading, 32)) / 2, 80, 32, SKYBLUE);

    Vector2 mouse = getVirtualMousePosition();
    float fw = 340.f, fh = 40.f, fx = (VIRTUAL_WIDTH - fw) / 2.f;

    DrawText("Server IP:", (int)fx, 195, 20, RAYWHITE);
    Rectangle ipBox{fx, 220.f, fw, fh};
    bool ipSel = (m_activeInputField == 0);
    DrawRectangleRec(ipBox, Color{10, 20, 35, 255});
    DrawRectangleLinesEx(ipBox, 2, ipSel ? SKYBLUE : LIGHTGRAY);
    DrawText(m_ipInput.c_str(), (int)(ipBox.x + 8), (int)(ipBox.y + 10), 20, RAYWHITE);
    if (!m_showSettingsModal && CheckCollisionPointRec(mouse, ipBox) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        m_activeInputField = 0;
    if (ipSel && !m_showSettingsModal)
        handleTextInput(m_ipInput, 64);

    float nextY = 290.f;

    if (!m_isCreating) {
        DrawText("Lobby Code:", (int)fx, (int)nextY - 5, 20, RAYWHITE);
        Rectangle codeBox{fx, nextY + 20.f, fw, fh};
        bool codeSel = (m_activeInputField == 1);
        DrawRectangleRec(codeBox, Color{10, 20, 35, 255});
        DrawRectangleLinesEx(codeBox, 2, codeSel ? SKYBLUE : LIGHTGRAY);
        DrawText(m_codeInput.c_str(), (int)(codeBox.x + 8), (int)(codeBox.y + 10), 20, RAYWHITE);
        if (!m_showSettingsModal && CheckCollisionPointRec(mouse, codeBox) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
            m_activeInputField = 1;
        if (codeSel && !m_showSettingsModal)
            handleTextInput(m_codeInput, 6);
        nextY += 80.f;
    }

    Rectangle btnConn{(VIRTUAL_WIDTH - 220.f) / 2.f, nextY + 20.f, 220.f, 45.f};
    bool hovConn = !m_showSettingsModal && CheckCollisionPointRec(mouse, btnConn);
    drawButton(btnConn, m_isCreating ? "Connect & Create" : "Connect & Join", hovConn);
    if (hovConn && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !m_ipInput.empty()) {
        playClick();
        if (m_owner) {
            if (m_isCreating)
                m_owner->connectAndCreate(m_ipInput, 9000);
            else
                m_owner->connectAndJoin(m_ipInput, 9000, m_codeInput);
        }
    }

    Rectangle btnBack{(VIRTUAL_WIDTH - 200.f) / 2.f, nextY + 80.f, 200.f, 45.f};
    bool hovBack = !m_showSettingsModal && CheckCollisionPointRec(mouse, btnBack);
    drawButton(btnBack, "Back to Menu", hovBack);
    if (hovBack && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        playClickMenu();
        m_owner->resetToMenu();
    }

    drawSettingsTriggerButton(40.0f, VIRTUAL_HEIGHT - 65.0f);
}

void GraphicalView::renderLobbyWait(const ClientState& state) {
    const auto sub = state.lobbySubState;
    const auto& code = state.lobbyCode;
    const auto& err  = state.lobbyError;

    if (sub == LobbySubState::Connecting) {
        DrawText("Connecting...", (VIRTUAL_WIDTH - MeasureText("Connecting...", 28)) / 2, 300, 28, RAYWHITE);
    } else if (sub == LobbySubState::ShowCode) {
        const char* h = "LOBBY CREATED";
        DrawText(h, (VIRTUAL_WIDTH - MeasureText(h, 32)) / 2, 120, 32, SKYBLUE);
        const char* sub1 = "Share this code with your opponent:";
        DrawText(sub1, (VIRTUAL_WIDTH - MeasureText(sub1, 20)) / 2, 200, 20, RAYWHITE);
        DrawText(code.c_str(), (VIRTUAL_WIDTH - MeasureText(code.c_str(), 64)) / 2, 240, 64, YELLOW);
        const char* sub2 = "Waiting for opponent to join...";
        DrawText(sub2, (VIRTUAL_WIDTH - MeasureText(sub2, 20)) / 2, 340, 20, LIGHTGRAY);
    } else if (sub == LobbySubState::Waiting) {
        const char* msg = "Joined! Waiting for game to start...";
        DrawText(msg, (VIRTUAL_WIDTH - MeasureText(msg, 22)) / 2, 300, 22, RAYWHITE);
    } else if (sub == LobbySubState::Error) {
        DrawText("Error", (VIRTUAL_WIDTH - MeasureText("Error", 28)) / 2, 250, 28, RED);
        DrawText(err.c_str(), (VIRTUAL_WIDTH - MeasureText(err.c_str(), 20)) / 2, 295, 20, LIGHTGRAY);
    }

    Vector2 mouse = getVirtualMousePosition();
    Rectangle btnBack{(VIRTUAL_WIDTH - 200.f) / 2.f, 430.f, 200.f, 45.f};
    bool hovBack = !m_showSettingsModal && CheckCollisionPointRec(mouse, btnBack);
    drawButton(btnBack, "Back to Menu", hovBack);
    if (hovBack && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        playClickMenu();
        if (m_owner) m_owner->resetToMenu();
    }
}

// ------------------------------------------------------------------ Board renderers

void GraphicalView::randomizeLocalFleet() {
    std::mt19937 rng{std::random_device{}()};
    m_localBoard.reset();
    auto placement = m_localBoard.generateRandomFleet(rng);   // resets internally
    m_pendingPlacements.clear();
    for (auto& [type, coordOrient] : placement) {
        auto& [coord, orient] = coordOrient;
        m_pendingPlacements.push_back({(int)type, coord.x, coord.y,
                                       orient == Orientation::Horizontal ? 0 : 1});
    }
}

void GraphicalView::drawLocalBoard(int startX, int startY, const Board& board) {
    for (int y = 0; y < Board::SIZE; ++y) {
        for (int x = 0; x < Board::SIZE; ++x) {
            Rectangle cell{(float)(startX + x * CELL_SIZE), (float)(startY + y * CELL_SIZE),
                           (float)CELL_SIZE, (float)CELL_SIZE};
            Color fill = Color{20, 40, 60, 255};
            CellState cs = board.getCell(x, y);
            if (cs != CellState::Empty && cs != CellState::Hit && cs != CellState::Miss)
                fill = DARKGRAY;
            DrawRectangleRec(cell, fill);
            DrawRectangleLinesEx(cell, 1, Color{50, 75, 100, 255});
        }
    }
}

void GraphicalView::renderPlacement(const ClientState& state) {
    Rectangle btnLeave{20.f, 20.f, 100.f, 35.f};
    bool hovLeave = !m_showSettingsModal && !m_showExitConfirm && CheckCollisionPointRec(getVirtualMousePosition(), btnLeave);
    drawButton(btnLeave, "< Menu", hovLeave);
    if (hovLeave && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        playClick();
        m_showExitConfirm = true;
    }

    if (m_placementSent) {
        const char* msg = "Fleet deployed — waiting for opponent...";
        DrawText(msg, (VIRTUAL_WIDTH - MeasureText(msg, 22)) / 2, VIRTUAL_HEIGHT / 2 - 11, 22, YELLOW);
        return;
    }

    drawSettingsTriggerButton(40.0f, VIRTUAL_HEIGHT - 65.0f);

    if (IsKeyPressed(KEY_R))
        m_placementOrientation = (m_placementOrientation == Orientation::Horizontal)
                                     ? Orientation::Vertical
                                     : Orientation::Horizontal;

    DrawText("FLEET DEPLOYMENT", (VIRTUAL_WIDTH - MeasureText("FLEET DEPLOYMENT", 30)) / 2, 35, 30, SKYBLUE);

    std::optional<ShipType> currentType;
    if (m_pendingPlacements.size() < standardFleet.size())
        currentType = standardFleet[m_pendingPlacements.size()];

    if (currentType) {
        Ship tmp(*currentType, m_placementOrientation);
        std::string msg = "Place your ";
        msg += tmp.name();
        msg += " (Length: " + std::to_string(tmp.length()) + "). [R] to rotate.";
        DrawText(msg.c_str(), (VIRTUAL_WIDTH - MeasureText(msg.c_str(), 20)) / 2, 80, 20, YELLOW);
    } else {
        const char* msg = "All ships placed! Click Confirm to send.";
        DrawText(msg, (VIRTUAL_WIDTH - MeasureText(msg, 20)) / 2, 80, 20, GREEN);
    }

    int gw = Board::SIZE * CELL_SIZE;
    int gx = (VIRTUAL_WIDTH - gw) / 2;
    int gy = 150;

    drawLocalBoard(gx, gy, m_localBoard);

    Vector2 mouse = getVirtualMousePosition();

    if (currentType) {
        Ship preview(*currentType, m_placementOrientation);
        int hx = (int)(mouse.x - gx) / CELL_SIZE;
        int hy = (int)(mouse.y - gy) / CELL_SIZE;
        if (hx >= 0 && hx < Board::SIZE && hy >= 0 && hy < Board::SIZE) {
            bool valid = m_localBoard.canPlaceShip(preview, {hx, hy});
            Color ghost = valid ? Color{0, 220, 100, 120} : Color{220, 40, 40, 120};
            bool horiz = (m_placementOrientation == Orientation::Horizontal);
            for (int i = 0; i < preview.length(); ++i) {
                int cx = horiz ? hx + i : hx;
                int cy = horiz ? hy : hy + i;
                if (cx < Board::SIZE && cy < Board::SIZE)
                    DrawRectangle(gx + cx * CELL_SIZE, gy + cy * CELL_SIZE, CELL_SIZE, CELL_SIZE, ghost);
            }
            if (!m_showSettingsModal && !m_showExitConfirm && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && valid) {
                auto ship = std::make_shared<Ship>(*currentType, m_placementOrientation);
                m_localBoard.placeShip(ship, {hx, hy});
                m_pendingPlacements.push_back({(int)*currentType, hx, hy,
                                                   m_placementOrientation == Orientation::Horizontal ? 0 : 1});
            }
        }
    }

    Rectangle btnAuto{(float)(gx + gw + 30), (float)(gy + 50), 160.f, 40.f};
    bool hovAuto = !m_showSettingsModal && !m_showExitConfirm && CheckCollisionPointRec(mouse, btnAuto);
    drawButton(btnAuto, "Auto-Deploy", hovAuto);
    if (hovAuto && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        playClick();
        randomizeLocalFleet();
    }

    if (m_pendingPlacements.size() == standardFleet.size()) {
        Rectangle btnConf{(float)(gx + gw + 30), (float)(gy + 110), 160.f, 40.f};
        bool hovConf = !m_showSettingsModal && !m_showExitConfirm && CheckCollisionPointRec(mouse, btnConf);
        drawButton(btnConf, "Confirm", hovConf);
        if (hovConf && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            playClick();
            if (m_owner && m_owner->sendPlacement(m_pendingPlacements))
                m_placementSent = true;
        }
    }

    DrawText("Orientation: [R] to Rotate", gx, gy + gw + 25, 18, RAYWHITE);
    DrawText(m_placementOrientation == Orientation::Horizontal ? "(Horizontal)" : "(Vertical)",
             gx + 230, gy + gw + 25, 18, SKYBLUE);
}

void GraphicalView::drawGrid(int startX, int startY, const std::vector<int>& cells, bool hideShips, bool isEnemy) {
    Vector2 mouse = getVirtualMousePosition();
    for (int y = 0; y < Board::SIZE; ++y) {
        for (int x = 0; x < Board::SIZE; ++x) {
            int idx = y * Board::SIZE + x;
            auto cs = (idx < (int)cells.size()) ? static_cast<CellState>(cells[idx]) : CellState::Empty;
            Rectangle cell{(float)(startX + x * CELL_SIZE), (float)(startY + y * CELL_SIZE),
                           (float)CELL_SIZE, (float)CELL_SIZE};
            Color fill = Color{20, 40, 60, 255};
            if (!hideShips && cs != CellState::Empty && cs != CellState::Hit && cs != CellState::Miss)
                fill = DARKGRAY;
            else if (cs == CellState::Hit)
                fill = RED;
            else if (cs == CellState::Miss)
                fill = WHITE;
            if (isEnemy && cs != CellState::Hit && cs != CellState::Miss && CheckCollisionPointRec(mouse, cell))
                fill = Color{40, 80, 120, 255};
            DrawRectangleRec(cell, fill);
            DrawRectangleLinesEx(cell, 1, Color{50, 75, 100, 255});
        }
    }
}

void GraphicalView::handleBoardClicks(int ex, int ey) {
    if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return;

    Vector2 mouse = getVirtualMousePosition();
    for (int y = 0; y < Board::SIZE; ++y) {
        for (int x = 0; x < Board::SIZE; ++x) {
            if (CheckCollisionPointRec(mouse, { (float)(ex + x * CELL_SIZE), (float)(ey + y * CELL_SIZE), (float)CELL_SIZE, (float)CELL_SIZE })) {
                
                if (m_abilityMode == AbilityMode::None) {
                    if (m_owner) m_owner->sendShot(x, y);
                }
                // Toggle for sonar mode: allows user to deselect ability to avoid misfire
                else if (m_abilityMode == AbilityMode::Sonar) {
                    if (m_owner) 
                        m_owner->sendAbility(static_cast<int>(Protocol::AbilityType::Sonar), x, y);

                    m_abilityMode = AbilityMode::None; // Exit targeting mode
                } 
                // Toggle for torpedo mode: allows user to deselect ability to avoid misfire
                else if (m_abilityMode == AbilityMode::Torpedo) {
                    if (m_owner) 
                        m_owner->sendAbility(static_cast<int>(Protocol::AbilityType::Torpedo), x, y,(m_abilityOrientation == Orientation::Horizontal) ? 0 : 1);

                    m_abilityMode = AbilityMode::None; // Exit targeting mode
                }
                // Toggle for BombingRun mode: allows user to deselect ability to avoid misfire
                else if (m_abilityMode == AbilityMode::BombingRun) {
                    if (m_owner) 
                        m_owner->sendAbility(static_cast<int>(Protocol::AbilityType::BombingRun), x, y,(m_abilityOrientation == Orientation::Horizontal) ? 0 : 1);

                    m_abilityMode = AbilityMode::None; // Exit targeting mode
                }
                return;
            }
        }
    }
}

void GraphicalView::renderGame(const ClientState& state) {
    const auto& status = state.statusMessage;

    Color statusColor = (state.serverState == Protocol::UserState::YourTurn) ? GREEN : ORANGE;
    DrawText(status.c_str(), (VIRTUAL_WIDTH - MeasureText(status.c_str(), 22)) / 2, 35, 22, statusColor);

    int gw = Board::SIZE * CELL_SIZE;
    int hgx = VIRTUAL_WIDTH / 2 - gw - 50;
    int egx = VIRTUAL_WIDTH / 2 + 50;
    int gy = 160;

    DrawText("YOUR FLEET", hgx + 110, gy - 30, 20, RAYWHITE);
    DrawText("RADAR / ENEMY FLEET", egx + 70, gy - 30, 20, RAYWHITE);

    drawSettingsTriggerButton(40.0f, VIRTUAL_HEIGHT - 65.0f);

    drawGrid(hgx, gy, state.yourBoard, false, false);
    drawGrid(egx, gy, state.enemyBoard, true, true);

    // --- ENEMY SONAR PULSATING VISUAL ---
    if (state.lastAbilityType == static_cast<int>(Protocol::AbilityType::Sonar) && 
        state.lastAbilityX != -1 && 
        state.localPlayerIdx != -1 &&
        state.lastShooter != state.localPlayerIdx) // Checks if the enemy used it
    {
        // Pulse effect using sin() based on game time
        float time = (float)GetTime();
        float pulse = (sinf(time * 4.0f) + 1.0f) / 2.0f; // 0.0 to 1.0
        Color sonarColor = Fade(YELLOW, 0.3f + 0.7f * pulse); // Pulses between dim and bright

        int cx = state.lastAbilityX;
        int cy = state.lastAbilityY;

        // Draw 3x3 area on the player's own board (hgx, gy)
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                int drawX = cx + dx;
                int drawY = cy + dy;
                if (drawX >= 0 && drawX < Board::SIZE && drawY >= 0 && drawY < Board::SIZE) {
                    // Draw filled translucent box + outline
                    Rectangle cell{
                        (float)(hgx + drawX * CELL_SIZE), 
                        (float)(gy + drawY * CELL_SIZE), 
                        (float)CELL_SIZE, 
                        (float)CELL_SIZE
                    };
                    DrawRectangleRec(cell, Fade(sonarColor, 0.2f));
                    DrawRectangleLinesEx(cell, 2, sonarColor);
                }
            }
        }
    }

    // --- ABILITY INPUT & UI ---
    if (!m_showSettingsModal && !m_showExitConfirm && state.serverState == Protocol::UserState::YourTurn) {
        // Toggle Sonar
        if (IsKeyPressed(KEY_SPACE) && abilityAvailable(state, Protocol::AbilityType::Sonar)) {
            m_abilityMode = (m_abilityMode == AbilityMode::Sonar) ? AbilityMode::None : AbilityMode::Sonar;
            AudioManager::instance().playSFX(SoundEffect::Sonar);
        }

        // Toggle Torpedo
        if (IsKeyPressed(KEY_T) && abilityAvailable(state, Protocol::AbilityType::Torpedo)) {
            m_abilityMode = (m_abilityMode == AbilityMode::Torpedo) ? AbilityMode::None : AbilityMode::Torpedo;
            AudioManager::instance().playSFX(SoundEffect::ButtonClick);
        }
        // Rotate Torpedo
        if (m_abilityMode == AbilityMode::Torpedo && IsKeyPressed(KEY_R)) {
            m_abilityOrientation = (m_abilityOrientation == Orientation::Horizontal) ? Orientation::Vertical : Orientation::Horizontal;
        }

        // Toggle BombingRun
        if (IsKeyPressed(KEY_B) && abilityAvailable(state, Protocol::AbilityType::BombingRun)) {
            m_abilityMode = (m_abilityMode == AbilityMode::BombingRun) ? AbilityMode::None : AbilityMode::BombingRun;
            AudioManager::instance().playSFX(SoundEffect::BombingRun);
        }
        // Rotate BombingRun (NEW)
        if (m_abilityMode == AbilityMode::BombingRun && IsKeyPressed(KEY_R)) {
            m_abilityOrientation = (m_abilityOrientation == Orientation::Horizontal) ? Orientation::Vertical : Orientation::Horizontal;
        }

        // Cancel
        if (IsKeyPressed(KEY_ESCAPE)) m_abilityMode = AbilityMode::None;

        // Handle clicks (now aware of ability mode)
        handleBoardClicks(egx, gy);

        // --- PREVIEW OVERLAYS ---
        Vector2 mouse = getVirtualMousePosition();
        int hx = (int)(mouse.x - egx) / CELL_SIZE;
        int hy = (int)(mouse.y - gy) / CELL_SIZE;

        if (hx >= 0 && hx < Board::SIZE && hy >= 0 && hy < Board::SIZE) {
            if (m_abilityMode == AbilityMode::Sonar) {
                // Draw 3x3 Sonar Preview
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        int cx = hx + dx, cy = hy + dy;
                        if (cx >= 0 && cx < Board::SIZE && cy >= 0 && cy < Board::SIZE) {
                            DrawRectangleLinesEx({(float)(egx + cx * CELL_SIZE), (float)(gy + cy * CELL_SIZE), 
                                                  (float)CELL_SIZE, (float)CELL_SIZE}, 2, YELLOW);
                        }
                    }
                }
            } else if (m_abilityMode == AbilityMode::Torpedo) {
                // Draw Torpedo Line Preview (Full Row/Column)
                for (int i = 0; i < Board::SIZE; ++i) {
                    int drawX = (m_abilityOrientation == Orientation::Horizontal) ? i : hx;
                    int drawY = (m_abilityOrientation == Orientation::Vertical) ? i : hy;
                    
                    DrawRectangleLinesEx(
                        {(float)(egx + drawX * CELL_SIZE), (float)(gy + drawY * CELL_SIZE), 
                         (float)CELL_SIZE, (float)CELL_SIZE}, 
                        2, RED
                    );
                }
            } else if (m_abilityMode == AbilityMode::BombingRun) {
                // Draw 3x1 Bombing Run Preview
                for (int i = 0; i < 3; ++i) {
                    int drawX = (m_abilityOrientation == Orientation::Horizontal) ? hx + i : hx;
                    int drawY = (m_abilityOrientation == Orientation::Vertical) ? hy + i : hy;

                    // Ensure the 3-cell strike zone stays within the board
                    if (drawX >= 0 && drawX < Board::SIZE && drawY >= 0 && drawY < Board::SIZE) {
                        Rectangle cell = {
                            (float)(egx + drawX * CELL_SIZE), 
                            (float)(gy + drawY * CELL_SIZE), 
                            (float)CELL_SIZE, 
                            (float)CELL_SIZE
                        };
                        
                        // Draw a translucent orange fill and a solid outline
                        DrawRectangleRec(cell, Fade(ORANGE, 0.2f));
                        DrawRectangleLinesEx(cell, 2, ORANGE);
                    }
                }
            }
        }
    } else if (state.serverState != Protocol::UserState::YourTurn) {
        m_abilityMode = AbilityMode::None; // Reset if turn ends
    }

    // --- ABILITY BAR ---
    int barY = gy + gw + 30;
    float btnW = 160.0f;
    float btnH = 40.0f;
    float gap = 20.0f;
    
    float totalW = (btnW * 3) + (gap * 2);
    float startX = (VIRTUAL_WIDTH - totalW) / 2.0f;

    // Helper to check if a ship is still alive on the board (not hit/sunk)
    auto isShipAlive = [&](CellState shipCell) {
        for (int val : state.yourBoard) {
            if (val == static_cast<int>(shipCell)) return true;
        }
        return false;
    };

    bool destroyerAlive = isShipAlive(CellState::Destroyer);
    bool submarineAlive = isShipAlive(CellState::Submarine);
    bool carrierAlive = isShipAlive(CellState::Carrier);
    
    // ================= SONAR =================
    Rectangle btnSonar{startX, (float)barY, btnW, btnH};
    bool hovSonar = !m_showSettingsModal && CheckCollisionPointRec(getVirtualMousePosition(), btnSonar);
    
    int sonarCharges = static_cast<int>(state.abilityCharges.size()) > 0 ? state.abilityCharges[0] : 0;
    bool sonarAvail = abilityAvailable(state, Protocol::AbilityType::Sonar);
    bool sonarActive = (m_abilityMode == AbilityMode::Sonar);
    
    // Draw Button
    const char* sonarText = sonarActive ? "Cancel Sonar" : "[SPACE] Sonar";
    drawButton(btnSonar, sonarText, hovSonar);
    
    // Draw Subtext (Sunk > Used > Remaining)
    std::string sonarSub = "";
    Color sonarSubColor = LIGHTGRAY;
    if (!destroyerAlive) {
        sonarSub = "Destroyer Sunk";
        sonarSubColor = RED;
        DrawRectangleLinesEx(btnSonar, 2, RED);
    } else if (sonarCharges == 0) {
        sonarSub = "Used";
        sonarSubColor = DARKGRAY;
        DrawRectangleLinesEx(btnSonar, 2, DARKGRAY);
    } else {
        sonarSub = "Remaining: " + std::to_string(sonarCharges);
    }
    DrawText(sonarSub.c_str(), (int)(btnSonar.x + (btnSonar.width - MeasureText(sonarSub.c_str(), 16)) / 2), barY + btnH + 5, 16, sonarSubColor);

    if (hovSonar && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && sonarAvail && state.serverState == Protocol::UserState::YourTurn) {
        m_abilityMode = sonarActive ? AbilityMode::None : AbilityMode::Sonar;
        AudioManager::instance().playSFX(SoundEffect::ButtonClick);
    }

    // ================= TORPEDO =================
    Rectangle btnTorpedo{startX + btnW + gap, (float)barY, btnW, btnH};
    bool hovTorpedo = !m_showSettingsModal && CheckCollisionPointRec(getVirtualMousePosition(), btnTorpedo);
    
    int torpCharges = static_cast<int>(state.abilityCharges.size()) > 1 ? state.abilityCharges[1] : 0;
    bool torpAvail = abilityAvailable(state, Protocol::AbilityType::Torpedo);
    bool torpActive = (m_abilityMode == AbilityMode::Torpedo);
    
    // Draw Button
    const char* torpText = torpActive ? "Cancel Torpedo" : "[T] Torpedo";
    drawButton(btnTorpedo, torpText, hovTorpedo);
    
    // Draw Subtext (Sunk > Used > Remaining)
    std::string torpSub = "";
    Color torpSubColor = LIGHTGRAY;
    if (!submarineAlive) {
        torpSub = "Submarine Sunk";
        torpSubColor = RED;
        DrawRectangleLinesEx(btnTorpedo, 2, RED);
    } else if (torpCharges == 0) {
        torpSub = "Used";
        torpSubColor = DARKGRAY;
        DrawRectangleLinesEx(btnTorpedo, 2, DARKGRAY);
    } else {
        torpSub = "Remaining: " + std::to_string(torpCharges);
    }
    DrawText(torpSub.c_str(), (int)(btnTorpedo.x + (btnTorpedo.width - MeasureText(torpSub.c_str(), 16)) / 2), barY + btnH + 5, 16, torpSubColor);

    if (hovTorpedo && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && torpAvail && state.serverState == Protocol::UserState::YourTurn) {
        m_abilityMode = torpActive ? AbilityMode::None : AbilityMode::Torpedo;
        AudioManager::instance().playSFX(SoundEffect::ButtonClick);
    }

    // ================= BOMBING RUN =================
    Rectangle btnBomb{startX + (btnW + gap) * 2, (float)barY, btnW, btnH};
    bool hovBomb = !m_showSettingsModal && CheckCollisionPointRec(getVirtualMousePosition(), btnBomb);
    
    int bombCharges = static_cast<int>(state.abilityCharges.size()) > 2 ? state.abilityCharges[2] : 0;
    bool bombAvail = abilityAvailable(state, Protocol::AbilityType::BombingRun);
    bool bombActive = (m_abilityMode == AbilityMode::BombingRun);
    
    // Draw Button
    const char* bombText = bombActive ? "Cancel Bombing" : "[B] Bombing";
    drawButton(btnBomb, bombText, hovBomb);
    
    // Draw Subtext (Sunk > Used > Remaining)
    std::string bombSub = "";
    Color bombSubColor = LIGHTGRAY;
    if (!carrierAlive) {
        bombSub = "Carrier Sunk";
        bombSubColor = RED;
        DrawRectangleLinesEx(btnBomb, 2, RED);
    } else if (bombCharges == 0) {
        bombSub = "Used";
        bombSubColor = DARKGRAY;
        DrawRectangleLinesEx(btnBomb, 2, DARKGRAY);
    } else {
        bombSub = "Remaining: " + std::to_string(bombCharges);
    }
    DrawText(bombSub.c_str(), (int)(btnBomb.x + (btnBomb.width - MeasureText(bombSub.c_str(), 16)) / 2), barY + btnH + 5, 16, bombSubColor);

    if (hovBomb && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && bombAvail && state.serverState == Protocol::UserState::YourTurn) {
        m_abilityMode = bombActive ? AbilityMode::None : AbilityMode::BombingRun;
        AudioManager::instance().playSFX(SoundEffect::ButtonClick);
    }

    // Orientation Indicator
    if (torpActive || bombActive) {
        const char* rotStr = (m_abilityOrientation == Orientation::Horizontal) ? "[R] Horizontal" : "[R] Vertical";
        DrawText(rotStr, startX + totalW + 20, barY + 10, 18, SKYBLUE);
    }

    // --- MENU BUTTON ---
    Rectangle btnLeave{20.f, 20.f, 100.f, 35.f};
    bool hovLeave = !m_showSettingsModal && !m_showExitConfirm && CheckCollisionPointRec(getVirtualMousePosition(), btnLeave);
    drawButton(btnLeave, "< Menu", hovLeave);
    if (hovLeave && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        playClick();
        m_showExitConfirm = true;
    }
}

void GraphicalView::renderGameOver(const ClientState& state) {
    const bool won = (state.serverState == Protocol::UserState::Victory);
    const char* headline = won ? "VICTORY!" : "DEFEAT";
    DrawText(headline, (VIRTUAL_WIDTH - MeasureText(headline, 72)) / 2,
             VIRTUAL_HEIGHT / 2 - 80, 72, won ? GREEN : RED);
    DrawText(state.statusMessage.c_str(),
             (VIRTUAL_WIDTH - MeasureText(state.statusMessage.c_str(), 22)) / 2,
             VIRTUAL_HEIGHT / 2 + 20, 22, RAYWHITE);

    Rectangle btnMenu{(VIRTUAL_WIDTH - 200.f) / 2.f, VIRTUAL_HEIGHT / 2.f + 80.f, 200.f, 45.f};
    bool hovMenu = CheckCollisionPointRec(getVirtualMousePosition(), btnMenu);
    drawButton(btnMenu, "Back to Menu", hovMenu);
    if (hovMenu && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        playClickMenu();
        if (m_owner) m_owner->resetToMenu();
    }
}


