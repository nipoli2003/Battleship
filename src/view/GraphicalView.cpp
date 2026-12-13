#include "view/GraphicalView.hpp"
#include "app/AppController.hpp"
#include "app/AudioManager.hpp"
#include "app/ClientState.hpp"
#include "model/Board.hpp"
#include "raylib.h"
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

    // ----- sequences -----------------------------------------------------

    constexpr int KONAMI_SEQUENCE[] = { KEY_UP, KEY_UP, KEY_DOWN, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_LEFT, KEY_RIGHT };
    constexpr int KONAMI_LENGTH = 8;

    // ----- nuke easter egg -------------------------------------------------
    constexpr int NUKE_CLICKS_REQUIRED = 5;         // consecutive clicks on the same shot cell to trigger
    constexpr float NUKE_EXPLOSION_DURATION = 2.4f; // seconds the explosion animation plays for

    // ---- in game text ---------------------------------------------------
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

    // Word-wrapped text. Returns the y coordinate just below the last line drawn.
    float drawWrapped(const char* text, float x, float y, float maxW, float size, float lineH, Color c) {
        std::string src(text);
        src.push_back(' ');
        std::string line, word;
        for (char ch : src) {
            if (ch != ' ') {
                word.push_back(ch);
                continue;
            }
            if (word.empty()) continue;
            std::string trial = line.empty() ? word : line + " " + word;
            if (!line.empty() && textW(trial.c_str(), size) > maxW) {
                drawT(line.c_str(), x, y, size, c);
                y += lineH;
                line = word;
            } else {
                line = trial;
            }
            word.clear();
        }
        if (!line.empty()) {
            drawT(line.c_str(), x, y, size, c);
            y += lineH;
        }
        return y;
    }

    // Mouse -> board cell, with correct handling of negative offsets.
    bool cellAt(Vector2 m, int ox, int oy, int cell, int size, int& cx, int& cy) {
        int x = static_cast<int>(std::floor((m.x - ox) / cell));
        int y = static_cast<int>(std::floor((m.y - oy) / cell));
        if (x < 0 || y < 0 || x >= size || y >= size) return false;
        cx = x;
        cy = y;
        return true;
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
    void quad(Vector2 a, Vector2 b, Vector2 c, Vector2 d, Color k) {
        tri(a, b, c, k);
        tri(a, c, d, k);
    }
    static inline Vector2 pt(float x, float waterY, float s, float px, float py) {
        return (Vector2){x + px * s, waterY + py * s};
    }
    static inline void rect(float x, float waterY, float s, float rx, float ry, float rw, float rh, Color c) {
        DrawRectangleRec((Rectangle){x + rx * s, waterY + ry * s, rw * s, rh * s}, c);
    }

    // ---- Main UI elements -----------------------------------------------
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
    // Waving ensign. (fx, fy) = top of the flag pole, the flag streams to the left.
    void drawFlag(float fx, float fy, float s, float t, Color col) {
        float w1 = std::sin(t * 7.0f) * 1.3f, w2 = std::sin(t * 7.0f + 0.9f) * 1.3f;
        Vector2 a{fx, fy}, b{fx - 13.0f * s, fy + w1 * s};
        Vector2 c{fx - 13.0f * s, fy + (6.0f + w2) * s}, d{fx, fy + 6.0f * s};
        tri(a, b, c, col);
        tri(a, c, d, col);
    }
    // Destroyer / frigate. Length 228.
    void drawWarship(float x, float waterY, float s, Color col, float t) {
        const Color light = mixColor(col, WHITE, 0.22f);
        const Color dark = mixColor(col, BLACK, 0.40f);
        const Color band = mixColor(col, COL_BAD, 0.32f);
        
        // --- UPDATED HULL TOP ---
        const Vector2 top[7] = {
            pt(x, waterY, s, 0, -14), pt(x, waterY, s, 40, -14.5f), pt(x, waterY, s, 90, -15.5f),
            pt(x, waterY, s, 140, -17), pt(x, waterY, s, 180, -21), pt(x, waterY, s, 205, -24), // Lowered 205 point
            pt(x, waterY, s, 228, -28) // Lowered tip (was -34)
        };
        // --- UPDATED HULL BOTTOM ---
        const Vector2 bot[7] = {
            pt(x, waterY, s, 8, 2), pt(x, waterY, s, 40, 2), pt(x, waterY, s, 90, 2),
            pt(x, waterY, s, 140, 2), pt(x, waterY, s, 180, 2), pt(x, waterY, s, 205, -10), // Raised bottom 205 point
            pt(x, waterY, s, 228, -28) // Matches tip
        };
        for (int i = 0; i < 6; ++i) quad(top[i], top[i + 1], bot[i + 1], bot[i], col);
        for (int i = 0; i < 6; ++i) DrawLineEx(top[i], top[i + 1], 1.3f * s, light);
        rect(x, waterY, s, 8, -3.2f, 178, 3.0f, band);
        for (float px = 22; px < 170; px += 13)
            DrawCircleV(pt(x, waterY, s, px, -8.5f), 0.9f * s, Fade(COL_WARN, 0.85f));

        // turrets + barrels
        quad(pt(x, waterY, s, 26, -15), pt(x, waterY, s, 52, -15), pt(x, waterY, s, 48, -24), pt(x, waterY, s, 31, -24), col);
        DrawLineEx(pt(x, waterY, s, 31, -21), pt(x, waterY, s, 6, -25), 2.2f * s, col);
        quad(pt(x, waterY, s, 150, -17), pt(x, waterY, s, 176, -17.5f), pt(x, waterY - 5, s, 172, -26), pt(x, waterY - 5, s, 155, -26), col);
        DrawLineEx(pt(x, waterY - 5, s, 172, -22), pt(x, waterY - 5, s, 210, -30), 2.2f * s, col);

        // deckhouse + bridge
        quad(pt(x, waterY, s, 60, -15), pt(x, waterY, s, 134, -16), pt(x, waterY, s, 130, -34), pt(x, waterY, s, 68, -34), col);
        quad(pt(x, waterY, s, 84, -34), pt(x, waterY, s, 116, -34), pt(x, waterY, s, 111, -50), pt(x, waterY, s, 92, -50), col);
        rect(x, waterY, s, 94, -46, 16, 2.2f, Fade(COL_WARN, 0.9f));
        for (float px = 72; px < 126; px += 9) rect(x, waterY, s, px, -27, 4, 2, Fade(COL_WARN, 0.7f));

        // mast, radar, warning light
        rect(x, waterY, s, 99, -92, 2.5f, 42, col);
        rect(x, waterY, s, 92, -78, 18, 2, col);
        float dw = 16.0f * fabsf(cosf(t * 2.2f)) + 1.5f;
        rect(x, waterY + 5, s, 100.2f - dw / 2.0f, -96.5f, dw, 2.4f, light);
        if (fmodf(t, 1.1f) < 0.25f) {
            DrawCircleV(pt(x, waterY + 5, s, 100.2f, -98.5f), 5.0f * s, Fade(COL_BAD, 0.25f));
            DrawCircleV(pt(x, waterY + 5, s, 100.2f, -98.5f), 1.7f * s, COL_BAD);
        }

        // stern rail, ensign, bow light
        rect(x, waterY, s, 6, -17.5f, 18, 0.7f, light);
        for (float px = 6; px <= 24; px += 6) rect(x, waterY, s, px, -17.5f, 0.8f, 3.5f, light);
        rect(x, waterY, s, 3, -36, 1.6f, 22, col);
        drawFlag(x + 3 * s, waterY - 36 * s, s, t, Fade(COL_BAD, 0.85f));
        DrawCircleV(pt(x, waterY, s, 227, -28), 1.3f * s, COL_ACCENT);
    }
    // Aircraft carrier. Length 272.
    void drawCarrier(float x, float waterY, float s, Color col, float t) {
        const Color light = mixColor(col, WHITE, 0.22f);
        const Color dark = mixColor(col, BLACK, 0.40f);
        const Color band = mixColor(col, COL_BAD, 0.32f);

        const Vector2 top[6] = {
            pt(x, waterY, s, 14, -16), pt(x, waterY, s, 70, -16), pt(x, waterY, s, 130, -16),
            pt(x, waterY, s, 200, -16), pt(x, waterY, s, 240, -17), pt(x, waterY, s, 272, -24)
        };
        const Vector2 bot[6] = {
            pt(x, waterY, s, 26, 2), pt(x, waterY, s, 70, 2), pt(x, waterY, s, 130, 2),
            pt(x, waterY, s, 200, 2), pt(x, waterY, s, 240, -2.7f), pt(x, waterY, s, 272, -24)
        };
        for (int i = 0; i < 5; ++i) quad(top[i], top[i + 1], bot[i + 1], bot[i], col);
        rect(x, waterY, s, 26, -3.2f, 210, 3.0f, band);
        rect(x, waterY, s, 30, -13, 90, 5.5f, Fade(COL_WARN, 0.20f));
        for (float px = 130; px < 232; px += 11)
            DrawCircleV(pt(x, waterY, s, px, -9), 0.9f * s, Fade(COL_WARN, 0.85f));
        rect(x, waterY, s, 60, -16, 14, 3, col);
        rect(x, waterY, s, 150, -16, 14, 3, col);

        // flight deck
        rect(x, waterY, s, 0, -24, 272, 8, col);
        rect(x, waterY, s, 0, -24, 272, 1.2f, light);
        rect(x, waterY, s, 0, -17.2f, 272, 1.2f, dark);
        rect(x, waterY, s, 185, -24, 26, 2.5f, dark);

        // parked fighters
        float jetPos[5] = {30, 55, 82, 112, 218};
        for (int j = 0; j < 5; ++j) {
            float px = jetPos[j];
            rect(x, waterY, s, px, -27, 13, 2.4f, light);
            tri(pt(x, waterY, s, px + 13, -27), pt(x, waterY, s, px + 17, -25.8f), pt(x, waterY, s, px + 13, -24.6f), light);
            tri(pt(x, waterY, s, px + 1, -27), pt(x, waterY, s, px - 1, -32.5f), pt(x, waterY, s, px + 4, -27), light);
            rect(x, waterY, s, px + 5, -24.8f, 6, 0.8f, light);
        }

        // chasing stern lights
        for (int i = 0; i < 6; ++i) {
            bool on = ((int)(t * 7.0f) % 6) == i;
            DrawCircleV(pt(x, waterY + 1, s, 3 + i * 5.0f, -25.3f), 1.0f * s, Fade(COL_WARN, on ? 0.95f : 0.30f));
        }

        // island + mast + radar
        quad(pt(x, waterY, s, 146, -24), pt(x, waterY, s, 182, -24), pt(x, waterY, s, 179, -44), pt(x, waterY, s, 150, -44), col);
        rect(x, waterY, s, 145, -42, 38, 3, col);
        quad(pt(x, waterY, s, 150, -44), pt(x, waterY, s, 176, -44), pt(x, waterY, s, 172, -56), pt(x, waterY, s, 154, -56), col);
        rect(x, waterY, s, 157, -52, 12, 2.2f, Fade(COL_WARN, 0.9f));
        for (float px = 150; px < 178; px += 6) rect(x, waterY, s, px, -36, 3, 2, Fade(COL_WARN, 0.7f));

        rect(x, waterY, s, 160, -80, 2.6f, 24, col);
        rect(x, waterY, s, 153, -72, 17, 2, col);
        rect(x, waterY, s, 170, -70, 1.0f, 14, col);
        float dw = 14.0f * fabsf(cosf(t * 1.8f)) + 1.5f;
        rect(x, waterY + 5, s, 161.3f - dw / 2.0f, -83.5f, dw, 2.4f, light);
        if (fmodf(t + 0.5f, 1.3f) < 0.22f) {
            DrawCircleV(pt(x, waterY + 5, s, 161.3f, -85), 5.0f * s, Fade(COL_BAD, 0.25f));
            DrawCircleV(pt(x, waterY + 5, s, 161.3f, -85), 1.7f * s, COL_BAD);
        }

        rect(x, waterY, s, 3, -34, 1.4f, 10, col);
        drawFlag(x + 3 * s, waterY - 34 * s, s, t, Fade(COL_BAD, 0.85f));
        DrawCircleV(pt(x + 6, waterY, s, 268, -24.5f), 1.3f * s, COL_ACCENT);
    }
    // Submarine, surfaced. Length 180.
    void drawSubmarine(float x, float waterY, float s, Color col, float t) {
        const Color light = mixColor(col, WHITE, 0.22f);
        const Color dark = mixColor(col, BLACK, 0.40f);

        // ---- HULL (x=30 to x=180) ----
        Vector2 top[19], bot[19];
        
        // Center the hull vertically for a perfectly symmetrical nose
        const float centerY = -4.5f;
        const float hullHeight = 9.5f; 

        for (int i = 0; i <= 18; ++i) {
            float u = (float)i / 18.0f; // 0.0 to 1.0
            float px = 30.0f + 150.0f * u; 
            
            // Cylinder for the first 50%, then a semi-circle for the nose
            float shape = 1.0f;
            if (u > 0.5f) {
                float v = (u - 0.5f) / 0.5f; // 0.0 to 1.0 over the nose
                shape = sqrtf(fmaxf(0.0f, 1.0f - v * v)); // Hemisphere curve
            }
            
            top[i] = pt(x, waterY, s, px, centerY - hullHeight * shape);
            bot[i] = pt(x, waterY, s, px, centerY + hullHeight * shape);
        }
        
        for (int i = 0; i < 18; ++i) quad(top[i], top[i + 1], bot[i + 1], bot[i], col);
        for (int i = 0; i < 18; ++i) DrawLineEx(top[i], top[i + 1], 1.4f * s, light);
        
        // Wet sheen along the waterline
        DrawLineEx(pt(x, waterY, s, 20, 0), pt(x, waterY, s, 176, 0), 1.2f * s, Fade(COL_ACCENT, 0.25f));

        // ---- STERN: TURBINE & BOTTLENECK (x=0 to x=30) ----
        rect(x, waterY, s, 0, -4, 8, 9, dark);
        rect(x, waterY, s, 7, -4.5f, 1.5f, 10, light); // Nozzle ring
        quad(pt(x, waterY, s, 8, -4), pt(x, waterY, s, 30, -14), pt(x, waterY, s, 30, 5), pt(x, waterY, s, 8, 5), col);

        // Vertical Stabilizers (Top & Bottom Fins)
        quad(pt(x, waterY, s, 10, -4), pt(x, waterY, s, 22, -4), pt(x, waterY, s, 18, -16), pt(x, waterY, s, 14, -16), col);
        quad(pt(x, waterY, s, 10, 5), pt(x, waterY, s, 22, 5), pt(x, waterY, s, 18, 12), pt(x, waterY, s, 14, 12), col);
        // ---------------------------------------------------

        // ---- DECK GUN ----
        rect(x, waterY - 4, s, 140, -15.0f, 7, 6, col);
        DrawLineEx(pt(x, waterY, s, 147, -15.5f), pt(x, waterY, s, 162, -17.5f), 1.4f * s, col);

        // ---- SAIL & DIVING PLANES (x=83 to x=117) ----
        quad(pt(x, waterY, s, 83, -12), pt(x, waterY, s, 117, -12), pt(x, waterY, s, 113, -32), pt(x, waterY, s, 89, -32), col);
        quad(pt(x, waterY, s, 81, -22), pt(x, waterY, s, 121, -22), pt(x, waterY, s, 119, -19.5f), pt(x, waterY, s, 83, -19.5f), col);
        for (float px = 95; px <= 107; px += 6) 
            DrawCircleV(pt(x, waterY, s, px, -27), 1.1f * s, Fade(COL_WARN, 0.8f));

        // ---- PERISCOPE, SNORKEL & ANTENNAS (x=99 to x=107) ----
        rect(x, waterY, s, 99, -48, 2, 16, col);
        rect(x, waterY, s, 100, -49.5f, 6, 2, col);
        rect(x, waterY, s, 107, -43, 1.6f, 11, col);
        
        // ---- ANIMATIONS ----
        DrawCircleV(pt(x, waterY, s, 106, -48.5f), 1.0f * s, Fade(WHITE, 0.45f + 0.45f * sinf(t * 3.0f)));
        if (fmodf(t, 2.0f) < 0.12f) 
            DrawCircleV(pt(x, waterY, s, 100, -50.5f), 1.4f * s, Fade(WHITE, 0.9f));
    }
    // Jet formations and solos
    void drawAircraft(float x, float y, float s, Color col, float t = 0.0f) {
        auto P = [&](float px, float py) { return Vector2{x + px * s, y + py * s}; };
        auto R = [&](float rx, float ry, float rw, float rh, Color c) {
            DrawRectangleRec(Rectangle{x + rx * s, y + ry * s, rw * s, rh * s}, c);
        };
        // convex quad, vertices in perimeter order
        auto quad = [&](Vector2 a, Vector2 b, Vector2 c, Vector2 d, Color k) {
            tri(a, b, c, k);
            tri(a, c, d, k);
        };

        const float tailX = -24.0f;
        const float flick = 0.5f + 0.5f * std::sin(t * 55.0f); // 0..1, fast flutter
        const Color light = mixColor(col, WHITE, 0.22f);
        const Color dark = mixColor(col, BLACK, 0.40f);

        // ---- contrail (fades out behind the jet)
        DrawRectangleGradientH(static_cast<int>(x + (tailX - 150.0f) * s), static_cast<int>(y - 1.5f * s),
                               static_cast<int>(150.0f * s), std::max(2, static_cast<int>(3.0f * s)),
                               Fade(WHITE, 0.0f), Fade(WHITE, 0.20f));

        // ---- afterburner: glow, outer flame, hot core
        const float len = 11.0f + 5.0f * flick;
        DrawCircleV(P(tailX - 3.0f, 0.0f), 9.0f * s, Fade(COL_WARN, 0.14f));
        tri(P(tailX, -3.2f), P(tailX - len, 0.0f), P(tailX, 3.2f), Fade(COL_WARN, 0.9f));
        tri(P(tailX, -1.6f), P(tailX - len * 0.6f, 0.0f), P(tailX, 1.6f), Color{255, 240, 200, 255});

        // ---- tail fin (swept) and tailplane
        quad(P(-20, -4), P(-27, -21), P(-17, -21), P(-4, -4), col);
        tri(P(-8, 2), P(-26, 7), P(-6, 7), col);

        // ---- main wing (delta) with a missile on the pylon
        quad(P(-2, 3), P(20, 3), P(8, 15), P(-8, 15), col);
        R(-2.0f, 14.5f, 13.0f, 2.0f, light);
        tri(P(11, 14.5f), P(15, 15.5f), P(11, 16.5f), light);

        // ---- fuselage: tapered body, nose cone, chin intake
        quad(P(-24, -4), P(10, -5.5f), P(10, 5.5f), P(-24, 4), col);
        quad(P(10, -5.5f), P(30, -3.5f), P(30, 4), P(10, 5.5f), col);
        tri(P(30, -3.5f), P(54, 1.5f), P(30, 4), col);
        quad(P(10, 5), P(27, 3.8f), P(25, 7.2f), P(12, 7.6f), col);
        R(-27.0f, -3.4f, 4.0f, 6.8f, dark); // engine nozzle

        // ---- canopy with a glint
        tri(P(12, -5.3f), P(19, -9.5f), P(28, -3.4f), col);
        tri(P(15, -5.6f), P(19.5f, -8.2f), P(25, -4.0f), Fade(COL_ACCENT, 0.55f));

        // ---- subtle top highlight along the spine
        R(-20.0f, -4.0f, 50.0f, 1.1f, Fade(WHITE, 0.10f));

        // ---- navigation lights: red wing tip, white tail strobe
        if (std::fmod(t, 1.4f) < 0.18f) {
            DrawCircleV(P(-8, 15), 1.6f * s, COL_BAD);
            DrawCircleV(P(-22, -21), 1.6f * s, WHITE);
        }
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
    void drawOcean(float t, int W, int H, bool ship, bool calm, float radarCenterY) {
        DrawRectangleGradientV(0, 0, W, H, COL_BG_TOP, COL_BG_BOT);

        // Aligned directly with the decorative diamond under the title (y = 279)
        const Vector2 radarCenter{W * 0.5f, radarCenterY};

        // soft glow aligned with radar center
        for (int i = 0; i < 6; ++i)
            DrawCircleV(radarCenter, 470.0f - i * 70.0f, Fade(COL_ACCENT, 0.012f));

        const float seaY = H * 0.62f;

        if (!calm) {
            // radar rings + sweep
            for (int i = 1; i <= 3; ++i)
                DrawRing(radarCenter, 150.0f * i - 1.0f, 150.0f * i, 0, 360, 96, Fade(COL_ACCENT, 0.05f));

            float a = t * 0.7f;
            // Raylib DrawCircleSector uses 0 deg = down (+Y) and rotates clockwise,
            // matching standard screen-space cos(a)/sin(a) with a -90 deg offset.
            float leadDeg = a * RAD2DEG;
            DrawCircleSector(radarCenter, 450.0f, leadDeg - 28.0f, leadDeg, 24, Fade(COL_ACCENT, 0.035f));
            DrawLineEx(radarCenter,
                    Vector2{radarCenter.x + std::cos(a) * 450.0f, radarCenter.y + std::sin(a) * 450.0f},
                    4.5f, Fade(COL_ACCENT, 0.11f));
        }

        if (ship) {
            const float speed = 52.0f;
            const float loopW = static_cast<float>(W) + 1750.0f;
            auto wrapX = [&](float offset) {
                return std::fmod(t * speed + offset, loopW) - 350.0f;
            };

            // --- AIRCRAFT PACK ---
            // 25% faster than the ships
            const float planeSpeed = speed * 1.50f; 
            auto wrapPlaneX = [&](float offset) {
                return std::fmod(t * planeSpeed + offset, loopW) - 350.0f;
            };

            float bobPlane = std::sin(t * 2.5f) * 2.0f; // Faster, gentler bobbing

            // ---------------------------------------------------------------------
            // Diamond-formation of 4 aircraft high in the sky
            // We pass the relative offsets directly into wrapPlaneX so they wrap individually
            drawAircraft(wrapPlaneX(950.0f), seaY - 140.0f + bobPlane, 0.8f, Color{42, 62, 82, 255}); // Leader
            drawAircraft(wrapPlaneX(900.0f), seaY - 170.0f + bobPlane, 0.8f, Color{36, 56, 76, 255}); // Left Wingman
            drawAircraft(wrapPlaneX(900.0f), seaY - 110.0f + bobPlane, 0.8f, Color{36, 56, 76, 255}); // Right Wingman
            drawAircraft(wrapPlaneX(840.0f), seaY - 140.0f + bobPlane, 0.8f, Color{30, 50, 70, 255}); // Tail

            // Lone fighters (wrapping independently)
            drawAircraft(wrapPlaneX(160.0f),  seaY - 380.0f + bobPlane, 0.8f, Color{30, 50, 70, 255});
            drawAircraft(wrapPlaneX(40.0f),   seaY - 370.0f + bobPlane, 0.8f, Color{30, 50, 70, 255});
            drawAircraft(wrapPlaneX(-1400.0f), seaY - 400.0f + bobPlane, 0.8f, Color{30, 50, 70, 255});
            drawAircraft(wrapPlaneX(-1700.0f), seaY - 390.0f + bobPlane, 0.8f, Color{30, 50, 70, 255});

            // ---------------------------------------------------------------------
            // Unequal spacing across the horizon:
            // 1. Submarine (far ahead)
            float bobSub = std::sin(t * 2.1f + 1.2f) * 2.2f;
            drawSubmarine(wrapX(1210.0f), seaY + 5.0f + bobSub, 0.90f, Color{22, 42, 60, 255}, t);

            // 2. Battleship (mid-pack)
            float bobShip = std::sin(t * 1.6f) * 3.0f;
            drawWarship(wrapX(520.0f), seaY + 3.0f + bobShip, 0.95f, Color{26, 48, 68, 255}, t);

            // 3. Aircraft Carrier (trailing behind with a wider gap)
            float bobCar = std::sin(t * 1.3f + 2.4f) * 2.5f;
            drawCarrier(wrapX(0.0f), seaY + 3.0f + bobCar, 0.92f, Color{20, 39, 56, 255}, t);
        }

        // sea body (also hides the ship's keel)
        DrawRectangleGradientV(0, static_cast<int>(seaY), W, H - static_cast<int>(seaY),
                            Color{14, 52, 84, 235}, Color{4, 12, 24, 255});

        const int layers = calm ? 2 : 4;
        for (int l = 0; l < layers; ++l) {
            float baseY = seaY + l * 52.0f;
            float amp = 5.0f + l * 3.0f;
            float sp = 0.9f + l * 0.35f;
            Vector2 prev{0, baseY};
            for (int x = 0; x <= W; x += 12) {
                float y = baseY + std::sin(x * 0.012f + t * sp + l * 1.7f) * amp +
                        std::sin(x * 0.027f - t * 0.8f) * amp * 0.4f;
                Vector2 cur{static_cast<float>(x), y};
                if (x > 0) DrawLineEx(prev, cur, 2.0f, Fade(COL_ACCENT, 0.06f + 0.03f * l));
                prev = cur;
            }
        }

        // Randomized once per run: first spawn delay, between 12 and 60 seconds.
        // const float DUCK_START_DELAY = 0.0f;
        static const float DUCK_START_DELAY = [] {
            std::mt19937 rng{std::random_device{}()};
            std::uniform_real_distribution<float> dist(12.0f, 60.0f);
            return dist(rng);
        }();

        constexpr float DUCK_MARGIN = 60.0f;        // how far off-screen it starts/ends, like the ships' 350/1750
        constexpr float DUCK_CROSS_TIME = 80.0f;    // seconds to sail from off-left to off-right
        constexpr float DUCK_CYCLE_LENGTH = 800.0f; // full period; DUCK_CROSS_TIME / DUCK_CYCLE_LENGTH ~= visible fraction

        // rare rubber duck sailing past, off-screen to off-screen, like the ships
        const float duckLoopW = static_cast<float>(W) + 2.0f * DUCK_MARGIN;
        float cycleT = std::fmod(t - DUCK_START_DELAY, DUCK_CYCLE_LENGTH);
        if (t > DUCK_START_DELAY && cycleT < DUCK_CROSS_TIME) {
            const float bobDuck = std::sin(t * 2.0f) * 2.0f;
            const float travel = cycleT / DUCK_CROSS_TIME; // 0..1 across the crossing
            const float duckX = travel * duckLoopW - DUCK_MARGIN;
            const float duckY = seaY + 18.0f + bobDuck;
            DrawCircleV(Vector2{duckX, duckY}, 8.0f, Color{246, 205, 54, 255});
            DrawCircleV(Vector2{duckX + 7.0f, duckY - 5.0f}, 5.5f, Color{255, 220, 67, 255});
            tri(Vector2{duckX + 12.0f, duckY - 7.0f}, Vector2{duckX + 18.0f, duckY - 4.0f}, Vector2{duckX + 12.0f, duckY - 1.0f}, Color{235, 128, 35, 255});
            DrawCircleV(Vector2{duckX + 8.5f, duckY - 6.5f}, 1.2f, Color{20, 25, 30, 255});
        }
    }

    void drawInputBox(Rectangle b, const std::string& text, bool active, const char* placeholder) {
        fillRounded(b, 8, COL_INPUT);
        strokeRounded(b, 8, active ? 2.0f : 1.5f, active ? COL_ACCENT : COL_PANEL_EDGE);
        const float fs = 20.0f;
        const float ty = b.y + (b.height - fs) / 2.0f;
        if (text.empty() && placeholder)
            drawT(placeholder, b.x + 14, ty, fs, Fade(COL_TEXT_DIM, 0.6f));
        else
            drawT(text.c_str(), b.x + 14, ty, fs, COL_TEXT);
        if (active && std::fmod(GetTime(), 1.0) < 0.55) {
            float cx = b.x + 14 + (text.empty() ? 0.0f : textW(text.c_str(), fs)) + 3.0f;
            DrawRectangleRec(Rectangle{cx, b.y + 9, 2, b.height - 18}, COL_ACCENT);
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

    // Supersampled render target: everything is drawn at 2x and filtered down.
    m_target = LoadRenderTexture(VIRTUAL_WIDTH * SUPERSAMPLE, VIRTUAL_HEIGHT * SUPERSAMPLE);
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
        case ButtonStyle::Danger:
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
    // fillRounded(Rectangle{r.x + 2, r.y - 4, r.width - 4, r.height * 0.045f}, 8, Fade(WHITE, hovered ? 0.10f : 0.045f));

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
    const float knobRadius = bounds.height * 0.95f;

    Rectangle hitArea{bounds.x - knobRadius, bounds.y - 8.0f, bounds.width + 2.0f * knobRadius, bounds.height + 16.0f};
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

    drawT(label, bounds.x, bounds.y - 30, 18, COL_TEXT);
    std::string valStr = std::to_string(displayValue) + "%";
    drawTR(valStr.c_str(), bounds.x + bounds.width, bounds.y - 30, 18, COL_ACCENT);

    fillRounded(bounds, bounds.height / 2.0f, COL_INPUT);
    strokeRounded(bounds, bounds.height / 2.0f, 1.0f, COL_PANEL_EDGE);

    float fillWidth = (static_cast<float>(displayValue) / 100.0f) * bounds.width;
    if (fillWidth > 1.0f)
        fillRounded(Rectangle{bounds.x, bounds.y, std::max(fillWidth, bounds.height), bounds.height},
                    bounds.height / 2.0f, COL_ACCENT);

    Vector2 knob{bounds.x + fillWidth, bounds.y + bounds.height / 2.0f};
    bool hot = isDragging || CheckCollisionPointCircle(mouse, knob, knobRadius);
    if (hot) DrawCircleV(knob, knobRadius + 6.0f, Fade(COL_ACCENT, 0.22f));
    DrawCircleV(knob, knobRadius, hot ? WHITE : Color{214, 226, 238, 255});
    DrawCircleV(knob, knobRadius * 0.42f, COL_ACCENT);

    if (displayValue != currentValue)
        return displayValue;
    return std::nullopt;
}

void GraphicalView::drawSettingsTriggerButton(float x, float y) {
    Vector2 mouse = getVirtualMousePosition();
    Rectangle cogBounds{x, y, 130.0f, 30.0f};
    bool hovered = CheckCollisionPointRec(mouse, cogBounds);

    if (hovered) fillRounded(cogBounds, 15, Fade(COL_ACCENT, 0.12f));
    Color c = hovered ? COL_ACCENT : COL_TEXT_DIM;
    drawGear(Vector2{cogBounds.x + 16.0f, cogBounds.y + 15.0f}, 8.0f, c);
    drawT("Settings", cogBounds.x + 36.0f, cogBounds.y + 5.0f, 18, c);

    if (hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        playClick();
        m_showSettingsModal = true;
    }
}

void GraphicalView::renderSettingsModal(const ClientState& state) {
    Vector2 mouse = getVirtualMousePosition();

    float modalW = 460.0f, modalH = 340.0f;
    float modalX = (VIRTUAL_WIDTH - modalW) / 2.0f;
    float modalY = (VIRTUAL_HEIGHT - modalH) / 2.0f;
    drawPanel(Rectangle{modalX, modalY, modalW, modalH}, 16, Color{15, 28, 43, 255}, COL_ACCENT);

    drawTC("AUDIO & SETTINGS", VIRTUAL_WIDTH / 2.0f, modalY + 24.0f, 26, COL_TEXT);
    DrawRectangleRec(Rectangle{modalX + 40, modalY + 64, modalW - 80, 1}, Fade(COL_ACCENT, 0.35f));

    Rectangle musicSliderRec{modalX + 40.0f, modalY + 120.0f, modalW - 80.0f, 12.0f};
    if (auto newVol = drawSlider(musicSliderRec, "Music Volume", state.musicVolume, m_draggingMusic)) {
        if (m_owner) m_owner->setMusicVolume(*newVol);
    }

    Rectangle sfxSliderRec{modalX + 40.0f, modalY + 190.0f, modalW - 80.0f, 12.0f};
    if (auto newVol = drawSlider(sfxSliderRec, "SFX Volume", state.sfxVolume, m_draggingSFX)) {
        if (m_owner) m_owner->setSFXVolume(*newVol);
    }

    Rectangle btnClose{modalX + (modalW - 160.0f) / 2.0f, modalY + modalH - 66.0f, 160.0f, 42.0f};
    bool hovClose = CheckCollisionPointRec(mouse, btnClose);
    drawButton(btnClose, "Close", hovClose, ButtonStyle::Primary);

    if ((hovClose && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) || IsKeyPressed(KEY_ESCAPE)) {
        playClickQuit();
        m_showSettingsModal = false;
        m_draggingMusic = false;
        m_draggingSFX = false;
    }
}

void GraphicalView::renderExitConfirmModal() {
    Vector2 mouse = getVirtualMousePosition();

    float modalW = 480.0f, modalH = 210.0f;
    float modalX = (VIRTUAL_WIDTH - modalW) / 2.0f;
    float modalY = (VIRTUAL_HEIGHT - modalH) / 2.0f;
    drawPanel(Rectangle{modalX, modalY, modalW, modalH}, 16, Color{15, 28, 43, 255}, COL_BAD);

    drawTC("Abandon the battle?", VIRTUAL_WIDTH / 2.0f, modalY + 34.0f, 26, COL_TEXT);
    drawTC("You will return to the main menu.", VIRTUAL_WIDTH / 2.0f, modalY + 74.0f, 18, COL_TEXT_DIM);

    float btnW = 150.0f, btnH = 42.0f, gap = 24.0f;
    float btnY = modalY + modalH - 70.0f;
    Rectangle btnYes{modalX + modalW / 2.0f - btnW - gap / 2.0f, btnY, btnW, btnH};
    Rectangle btnNo{modalX + modalW / 2.0f + gap / 2.0f, btnY, btnW, btnH};

    bool hovYes = CheckCollisionPointRec(mouse, btnYes);
    bool hovNo = CheckCollisionPointRec(mouse, btnNo);

    drawButton(btnYes, "Quit", hovYes, ButtonStyle::Danger);
    drawButton(btnNo, "Keep Fighting", hovNo, ButtonStyle::Secondary);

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
    Rectangle r{150, 60, 900, 580};
    drawPanel(r, 16, Color{15, 28, 43, 255}, COL_ACCENT);

    const float cx = r.x + r.width / 2.0f;
    const float left = r.x + 40.0f;
    const float inner = r.width - 80.0f;

    drawTitleText("HOW TO PLAY", cx, r.y + 20, 30, 6.0f, COL_TEXT);
    DrawRectangleRec(Rectangle{left, r.y + 66, inner, 1}, Fade(COL_ACCENT, 0.35f));

    // ---- the battle
    drawT("THE BATTLE", left, r.y + 84, 15, COL_ACCENT);
    static const char* battle[] = {
        "Place your fleet on the grid, then fire on the enemy waters in turns.",
        "Click a cell on the enemy grid to fire. A hit lets you fire again, a miss passes the turn.",
        "Sink the whole enemy fleet to win.",
    };
    float y = r.y + 110;
    for (const char* line : battle) {
        DrawPoly(Vector2{left + 5.0f, y + 10.0f}, 4, 5.0f, 45.0f, COL_ACCENT);
        y = drawWrapped(line, left + 22.0f, y, inner - 22.0f, 18, 24, COL_TEXT) + 6.0f;
    }

    // ---- fleet overview (built from the real fleet definition)
    y += 8.0f;
    drawT("YOUR FLEET", left, y, 15, COL_ACCENT);
    y += 26.0f;
    {
        struct Item { std::string label; int len; float w; };
        std::vector<Item> items;
        const float cellW = 18.0f, gapX = 34.0f;
        float total = -gapX;
        for (size_t i = 0; i < standardFleet.size(); ++i) {
            Ship s(standardFleet[i], Orientation::Horizontal);
            std::string label = std::string(s.name()) + " (" + std::to_string(s.length()) + ")";
            float w = std::max(s.length() * cellW, textW(label.c_str(), 14));
            items.push_back({label, s.length(), w});
            total += w + gapX;
        }
        float fx = cx - total / 2.0f;
        for (const Item& it : items) {
            float sx = fx + (it.w - it.len * cellW) / 2.0f;
            for (int k = 0; k < it.len; ++k) {
                Rectangle c{sx + k * cellW, y, cellW - 3.0f, 14.0f};
                fillRounded(c, 4, Color{104, 126, 148, 255});
                fillRounded(Rectangle{c.x + 2, c.y + 2, c.width - 4, 3}, 1.5f, Fade(WHITE, 0.16f));
            }
            drawTC(it.label.c_str(), fx + it.w / 2.0f, y + 22.0f, 14, COL_TEXT_DIM);
            fx += it.w + gapX;
        }
        y += 56.0f;
    }

    // ---- tactical abilities
    drawT("TACTICAL ABILITIES", left, y, 15, COL_ACCENT);
    drawTR("Using one ends your turn. It is lost when its ship is sunk.", r.x + r.width - 40.0f, y, 15, COL_TEXT_DIM);
    y += 30.0f;

    struct Ability { const char* name; const char* key; const char* ship; const char* desc; Color col; };
    static const Ability abilities[3] = {
        {"Sonar", "SPACE", "Destroyer  -  1 use", "Counts the enemy ships hiding in a 3x3 area around the target.", COL_WARN},
        {"Torpedo", "T", "Submarine  -  1 use", "Runs along a row or column and stops at the first ship. R rotates.", COL_BAD},
        {"Bombing Run", "B", "Carrier  -  3 uses", "Hits 3 cells in a line. R rotates.", ORANGE},
    };
    const float gap = 20.0f;
    const float cardW = (inner - 2 * gap) / 3.0f;
    const float cardH = std::max(120.0f, (r.y + r.height - 76.0f) - y);
    for (int i = 0; i < 3; ++i) {
        const Ability& a = abilities[i];
        Rectangle c{left + i * (cardW + gap), y, cardW, cardH};
        fillRounded(c, 12, Color{11, 22, 36, 255});
        strokeRounded(c, 12, 1.5f, Fade(a.col, 0.7f));

        drawT(a.name, c.x + 16, c.y + 14, 22, a.col);
        float bw = std::max(26.0f, textW(a.key, 13) + 14.0f);
        Rectangle badge{c.x + c.width - 16 - bw, c.y + 16, bw, 22};
        fillRounded(badge, 6, Fade(a.col, 0.25f));
        drawTC(a.key, badge.x + bw / 2.0f, badge.y + 4, 13, COL_TEXT);

        drawT(a.ship, c.x + 16, c.y + 46, 15, COL_TEXT_DIM);
        DrawRectangleRec(Rectangle{c.x + 16, c.y + 72, c.width - 32, 1}, Fade(a.col, 0.3f));
        drawWrapped(a.desc, c.x + 16, c.y + 84, c.width - 32, 16, 22, COL_TEXT);
    }

    Rectangle btnClose{cx - 80.0f, r.y + r.height - 60.0f, 160.0f, 40.0f};
    bool hov = CheckCollisionPointRec(getVirtualMousePosition(), btnClose);
    drawButton(btnClose, "Close", hov, ButtonStyle::Primary);
    if ((hov && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) || IsKeyPressed(KEY_ESCAPE)) {
        playClickQuit();
        m_showRulesModal = false;
    }
}

void GraphicalView::renderDifficultyModal() {
    Vector2 mouse = getVirtualMousePosition();
    const bool acceptInput = !m_difficultyModalJustOpened;
    m_difficultyModalJustOpened = false;
    DrawRectangle(0, 0, VIRTUAL_WIDTH, VIRTUAL_HEIGHT, Color{2, 6, 12, 200});

    const float modalW = 700.0f, modalH = 440.0f;
    const float modalX = (VIRTUAL_WIDTH - modalW) / 2.0f;
    const float modalY = (VIRTUAL_HEIGHT - modalH) / 2.0f;
    const float cx = VIRTUAL_WIDTH / 2.0f;
    drawPanel(Rectangle{modalX, modalY, modalW, modalH}, 16, Color{15, 28, 43, 255}, COL_ACCENT);
    drawTitleText("SELECT DIFFICULTY", cx, modalY + 22, 30, 5.0f, COL_TEXT);
    drawTC("Choose your opponent", cx, modalY + 64, 17, COL_TEXT_DIM);
    DrawRectangleRec(Rectangle{modalX + 40, modalY + 92, modalW - 80, 1}, Fade(COL_ACCENT, 0.35f));

    struct Level { const char* name; const char* tagline; Color col; BotDifficulty diff; int pips; };
    const Level levels[3] = {
        {"Easy", "A relaxed game", COL_GOOD, BotDifficulty::Easy, 1},
        {"Medium", "A balanced challenge", COL_WARN, BotDifficulty::Medium, 2},
        {"Hard", "No mercy", COL_BAD, BotDifficulty::Hard, 3},
    };
    const float cardW = 200.0f, cardH = 145.0f, gap = 20.0f;
    const float rowW = 3 * cardW + 2 * gap;
    const float rowX = modalX + (modalW - rowW) / 2.0f;
    const float rowY = modalY + 108.0f;
    for (int i = 0; i < 3; ++i) {
        const Level& lv = levels[i];
        Rectangle base{rowX + i * (cardW + gap), rowY, cardW, cardH};
        bool hov = acceptInput && CheckCollisionPointRec(mouse, base);
        Rectangle c = base;
        if (hov) c.y -= 3.0f;
        fillRounded(Rectangle{base.x, base.y + 5, base.width, base.height}, 12, Color{0, 0, 0, 90});
        fillRounded(c, 12, hov ? mixColor(Color{11, 22, 36, 255}, lv.col, 0.22f) : Color{11, 22, 36, 255});
        strokeRounded(c, 12, hov ? 2.5f : 1.5f, hov ? lv.col : Fade(lv.col, 0.55f));
        const float mx = c.x + c.width / 2.0f;
        drawTC(lv.name, mx, c.y + 18, 26, COL_TEXT);
        for (int k = 0; k < 3; ++k)
            DrawCircleV(Vector2{mx + (k - 1) * 24.0f, c.y + 68.0f}, 7.0f, k < lv.pips ? lv.col : Color{35, 52, 70, 255});
        DrawRectangleRec(Rectangle{c.x + 24, c.y + 94, c.width - 48, 1}, Fade(lv.col, 0.3f));
        drawTC(lv.tagline, mx, c.y + 109, 15, COL_TEXT_DIM);
        if (hov && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            playClick();
            m_showDifficultyModal = false;
            if (m_owner) m_owner->startLocalBotMatch(lv.diff, m_selectedBoardSize);
            return;
        }
    }
    drawBoardSizeSelector(cx, rowY + cardH + 18.0f, acceptInput);
    Rectangle btnBack{cx - 70.0f, modalY + modalH - 52.0f, 140.0f, 38.0f};
    bool hovBack = acceptInput && CheckCollisionPointRec(mouse, btnBack);
    drawButton(btnBack, "Back", hovBack);
    if (hovBack && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { playClick(); m_showDifficultyModal = false; }
    if (acceptInput && IsKeyPressed(KEY_ESCAPE)) m_showDifficultyModal = false;
}

void GraphicalView::drawBoardSizeSelector(float centerX, float y, bool acceptInput) {

    Vector2 mouse = getVirtualMousePosition();
    float selY = y;

    Rectangle btnSmaller{centerX - 150.0f, selY, 40.0f, 40.0f};
    Rectangle btnBigger {centerX + 110.0f, selY, 40.0f, 40.0f};

    bool hovSmaller = CheckCollisionPointRec(mouse,btnSmaller);
    bool hovBigger = CheckCollisionPointRec(mouse, btnBigger);
    drawButton(btnSmaller, "<", hovSmaller);
    drawButton(btnBigger, ">", hovBigger);

    std::string size_text = "Board: " + std::to_string(m_selectedBoardSize) + " x "
                                      + std::to_string(m_selectedBoardSize);
    int textSize = 22;
    DrawText(size_text.c_str(), (int)(centerX - MeasureText(size_text.c_str(), textSize) / 2.0f), 
            (int)(selY + 9.0f), textSize, RAYWHITE);
    if(acceptInput && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (hovSmaller && m_selectedBoardSize > Board::MIN_SIZE) {
            playClick();
            --m_selectedBoardSize;
        } else if (hovBigger && m_selectedBoardSize < Board::MAX_SIZE) {
            playClick();
            ++m_selectedBoardSize;
        }
    }
}

void GraphicalView::resetPlacementState(int boardSize, const std::vector<int>& islandMask) {
    m_localBoard = Board(boardSize);
    if (!islandMask.empty()) m_localBoard.applyIslands(islandMask);
    m_pendingPlacements.clear();
    m_placementOrientation = Orientation::Horizontal;
    m_placementSent = false;
    m_rainbowActive = false;
    m_konamiProgress.clear();
}

bool GraphicalView::abilityAvailable(const ClientState& state, Protocol::AbilityType t) const {
    if (state.isBotMatch) return false;

    int idx = static_cast<int>(t);
    if (idx < 0 || idx >= static_cast<int>(state.abilityCharges.size())) return false;
    if (state.abilityCharges[idx] <= 0) return false;

    // Check if the required ship is still alive on the board
    CellState requiredCell;
    
    if (t == Protocol::AbilityType::Sonar) {
        requiredCell = CellState::Destroyer;
    } else if (t == Protocol::AbilityType::Torpedo) {
        requiredCell = CellState::Submarine;
    } else if (t == Protocol::AbilityType::BombingRun) {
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

void GraphicalView::updateKonamiCode(const ClientState &state) {
    if (state.scene != AppScene::InGame)
        return;

    for (int k : {KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT}) {
        if (IsKeyPressed(k)) {
            size_t pos = m_konamiProgress.size();
            if (pos < KONAMI_LENGTH && k == KONAMI_SEQUENCE[pos]) {
                m_konamiProgress.push_back(k);
                AudioManager::instance().playSFX(SoundEffect::ButtonClick); // play hint for every correct turn
                if (m_konamiProgress.size() == KONAMI_LENGTH) {
                    AudioManager::instance().playSFX(SoundEffect::KonamiSuccess); // sequence success
                    m_rainbowActive = true;
                    m_konamiProgress.clear();
                }
            } else {
                // wrong key: restart, but allow this key to be the start of a new attempt
                m_konamiProgress.clear();
                if (k == KONAMI_SEQUENCE[0]) {
                    m_konamiProgress.push_back(k);
                    AudioManager::instance().playSFX(SoundEffect::ButtonClickQuit);
                }
            }
        }
    }
}

void GraphicalView::updateNukeEasterEgg(int x, int y, bool isBotMatch) {
    if (!isBotMatch) {
        m_nukeClickX = m_nukeClickY = -1;
        m_nukeClickCount = 0;
        return;
    }

    if (x == m_nukeClickX && y == m_nukeClickY) {
        ++m_nukeClickCount;
    } else {
        m_nukeClickX = x;
        m_nukeClickY = y;
        m_nukeClickCount = 1;
    }

    if (m_nukeClickCount >= NUKE_CLICKS_REQUIRED) {
        m_nukeTriggerTime = static_cast<float>(GetTime());
        m_nukeClickCount = 0; // require a fresh 5 to trigger again
        AudioManager::instance().playSFX(SoundEffect::BombingRun);
    }
}

void GraphicalView::render(const ClientState& state) {
    handleFullscreenToggle();
    updateKonamiCode(state);

    // Reset UI placement state on scene entry.
    if (state.scene == AppScene::InGame && m_prevScene != AppScene::InGame) {
        resetPlacementState(state.boardSize, state.islandMask);
    }
    m_prevScene = state.scene;

    // Don't leave the quit popup open if we've left the game (e.g. opponent disconnected).
    if (state.scene != AppScene::InGame)
        m_showExitConfirm = false;

    // The difficulty popup only belongs to the main menu.
    if (state.scene != AppScene::MainMenu)
        m_showDifficultyModal = false;

    BeginTextureMode(m_target);
    Camera2D cam{};
    cam.zoom = static_cast<float>(SUPERSAMPLE);
    BeginMode2D(cam);

    ClearBackground(BLANK); // transparent: the real ocean is drawn once, at window scale, below

    switch (state.scene) {
        case AppScene::TitleScreen:
            renderTitleScreen(state);
            break;
        case AppScene::MainMenu:
            renderMainMenu(state);
            break;
        case AppScene::OnlineLobbyWait: {
            if (state.lobbySubState == LobbySubState::Setup) renderLobbySetup(state);
            else renderLobbyWait(state);
            break;
        }
        case AppScene::InGame: {
            const auto s = state.serverState;
            if (s == Protocol::UserState::Victory || s == Protocol::UserState::Defeat) renderGameOver(state);
            else if (s == Protocol::UserState::None || s == Protocol::UserState::PlacementPhase) renderPlacement(state);
            else renderGame(state);
            break;
        }
    }

    if (m_showSettingsModal) renderSettingsModal(state);
    if (m_showExitConfirm) renderExitConfirmModal();
    if (m_showDifficultyModal) renderDifficultyModal();

    EndMode2D();
    EndTextureMode();

    BeginDrawing();
    ClearBackground(BLACK);

    // draw ocean for full window
    float scaleForRadar = std::min(static_cast<float>(GetScreenWidth()) / VIRTUAL_WIDTH, static_cast<float>(GetScreenHeight()) / VIRTUAL_HEIGHT);
    float oyForRadar = (GetScreenHeight() - VIRTUAL_HEIGHT * scaleForRadar) * 0.5f;
    float radarScreenY = oyForRadar + 279.0f * scaleForRadar;
    drawOcean(static_cast<float>(GetTime()), GetScreenWidth(), GetScreenHeight(), true, state.scene == AppScene::InGame, radarScreenY);

    // dim whole window (not just virtual) if any modal is open
    if (m_showSettingsModal || m_showExitConfirm || m_showDifficultyModal || m_showRulesModal) {
        DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), Color{2, 6, 12, 200});
    }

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

void GraphicalView::renderTitleScreen(const ClientState& /*state*/) {
    Vector2 mouse = getVirtualMousePosition();
    float time = static_cast<float>(GetTime());
    const float cx = VIRTUAL_WIDTH / 2.0f;

    drawTrackedC("CLASH OF THE DREADNOUGHTS", cx, 128, 20, 6.0f, COL_ACCENT);
    drawTitleText("BATTLESHIP", cx, 160, 96, 12.0f, COL_TEXT);

    // decorative rule under the title
    float rw = 360.0f;
    DrawRectangleRec(Rectangle{cx - rw / 2, 278, rw, 2}, Fade(COL_ACCENT, 0.55f));
    DrawPoly(Vector2{cx, 279}, 4, 6.0f, 45.0f, COL_ACCENT);

    float pulse = 0.35f + 0.65f * (0.5f * (std::sin(time * 3.5f) + 1.0f));
    drawTC("PRESS ANY KEY TO PLAY", cx, 540, 24, Fade(COL_TEXT, pulse));

    Rectangle cogBounds{40.0f, static_cast<float>(VIRTUAL_HEIGHT - 65), 140.0f, 32.0f};
    bool cogHover = CheckCollisionPointRec(mouse, cogBounds);
    drawSettingsTriggerButton(40.0f, VIRTUAL_HEIGHT - 65.0f);

    drawT("F / F11  -  Fullscreen", 40, VIRTUAL_HEIGHT - 30, 16, COL_TEXT_DIM);
    drawTR("Release 1.0", VIRTUAL_WIDTH - 40.0f, VIRTUAL_HEIGHT - 30, 16, COL_TEXT_DIM);

    bool keyPressed = (GetKeyPressed() > 0) && !IsKeyPressed(KEY_F) && !IsKeyPressed(KEY_F11);
    bool mouseClicked = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !cogHover;

    if (!m_showSettingsModal && (keyPressed || mouseClicked)) {
        if (m_owner) m_owner->goToMenu();
    }
}

void GraphicalView::renderMainMenu(const ClientState& /*state*/) {
    const float cx = VIRTUAL_WIDTH / 2.0f;
    drawTitleText("BATTLESHIP", cx, 62, 76, 10.0f, COL_TEXT);
    drawTrackedC("NAVAL COMBAT", cx, 150, 18, 8.0f, COL_ACCENT);

    Vector2 mouse = getVirtualMousePosition();

    const float panelW = 360.0f, panelH = 330.0f;
    Rectangle panel{(VIRTUAL_WIDTH - panelW) / 2.0f, 205.0f, panelW, panelH};
    drawPanel(panel, 18);

    float bw = 280.f, bh = 50.f, bx = panel.x + (panelW - bw) / 2.0f;
    float by = panel.y + 34.0f;
    const float step = 66.0f;

    Rectangle btnCreate{bx, by, bw, bh};
    bool hovCreate = !m_showSettingsModal && !m_showDifficultyModal && !m_showRulesModal && CheckCollisionPointRec(mouse, btnCreate);
    drawButton(btnCreate, "Create Lobby", hovCreate, ButtonStyle::Primary);
    if (hovCreate && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        playClick();
        m_isCreating = true;
        m_codeInput.clear();
        if (m_owner) m_owner->openLobbySetup();
    }

    Rectangle btnJoin{bx, by + step, bw, bh};
    bool hovJoin = !m_showSettingsModal && !m_showDifficultyModal && !m_showRulesModal && CheckCollisionPointRec(mouse, btnJoin);
    drawButton(btnJoin, "Join Lobby", hovJoin, ButtonStyle::Primary);
    if (hovJoin && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        playClick();
        m_isCreating = false;
        m_codeInput.clear();
        if (m_owner) m_owner->openLobbySetup();
    }

    Rectangle btnBot{bx, by + step * 2, bw, bh};
    bool hovBot = !m_showSettingsModal && !m_showDifficultyModal && !m_showRulesModal && CheckCollisionPointRec(mouse, btnBot);
    drawButton(btnBot, "Play vs Bot", hovBot, ButtonStyle::Primary);
    if (hovBot && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        playClick();
        m_showDifficultyModal = true;
        m_difficultyModalJustOpened = true;
    }

    

    Rectangle btnExit{bx, by + step * 3, bw, bh};
    bool hovExit = !m_showSettingsModal && !m_showDifficultyModal && !m_showRulesModal && CheckCollisionPointRec(mouse, btnExit);
    drawButton(btnExit, "Exit Game", hovExit, ButtonStyle::Danger);
    if (hovExit && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (m_owner) m_owner->requestExit();
    }

    if (!m_showSettingsModal && !m_showDifficultyModal && !m_showRulesModal) {
        drawSettingsTriggerButton(40.0f, VIRTUAL_HEIGHT - 65.0f);

        // "How to Play" link, same style as Settings, placed to its right
        Rectangle rulesBounds{180.0f, VIRTUAL_HEIGHT - 65.0f, 140.0f, 30.0f};
        bool hovRules = CheckCollisionPointRec(mouse, rulesBounds);
        if (hovRules) fillRounded(rulesBounds, 15, Fade(COL_ACCENT, 0.12f));
        Color c = hovRules ? COL_ACCENT : COL_TEXT_DIM;
        DrawRing(Vector2{rulesBounds.x + 16.0f, rulesBounds.y + 15.0f}, 8.0f, 9.5f, 0, 360, 24, c);
        drawTC("?", rulesBounds.x + 16.0f, rulesBounds.y + 7.0f, 14, c);
        drawT("How to Play", rulesBounds.x + 36.0f, rulesBounds.y + 5.0f, 18, c);
        if (hovRules && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            playClick();
            m_showRulesModal = true;
        }
    }
    if (m_showRulesModal) renderRulesModal();
}

void GraphicalView::renderLobbySetup(const ClientState& state) {
    const float cx = VIRTUAL_WIDTH / 2.0f;
    const char* heading = m_isCreating ? "CREATE LOBBY" : "JOIN LOBBY";
    drawTitleText(heading, cx, 62, 40, 6.0f, COL_TEXT);

    Vector2 mouse = getVirtualMousePosition();
    const float pw = 440.0f, py = 140.0f;
    const float px = (VIRTUAL_WIDTH - pw) / 2.0f;
    
    // --- ADJUSTED HEIGHT AND NEXTY TO MAKE ROOM FOR THE TOGGLE ---
    float nextY = py + (m_isCreating ? 240.0f : 216.0f); 
    const float panelH = m_isCreating ? 380.0f : 344.0f;
    drawPanel(Rectangle{px, py, pw, panelH}, 18);

    float fw = pw - 80.0f, fh = 44.0f, fx = px + 40.0f;

    drawT("SERVER IP", fx, py + 28, 16, COL_TEXT_DIM);
    Rectangle ipBox{fx, py + 52.f, fw, fh};
    bool ipSel = (m_activeInputField == 0);
    drawInputBox(ipBox, m_ipInput, ipSel, "e.g. 127.0.0.1");
    if (!m_showSettingsModal && CheckCollisionPointRec(mouse, ipBox) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        m_activeInputField = 0;
    if (ipSel && !m_showSettingsModal)
        handleTextInput(m_ipInput, 64);

    if (!m_isCreating) {
        drawT("LOBBY CODE", fx, py + 124, 16, COL_TEXT_DIM);
        Rectangle codeBox{fx, py + 148.f, fw, fh};
        bool codeSel = (m_activeInputField == 1);
        drawInputBox(codeBox, m_codeInput, codeSel, "6-character code");
        if (!m_showSettingsModal && CheckCollisionPointRec(mouse, codeBox) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
            m_activeInputField = 1;
        if (codeSel && !m_showSettingsModal)
            handleTextInput(m_codeInput, 6);
    } else {
        drawBoardSizeSelector(cx, py + 118.0f, !m_showSettingsModal);
        
        // --- ADD THE ISLAND TOGGLE BUTTON ---
        Rectangle btnIslands{cx - 120.0f, py + 172.0f, 240.0f, 40.0f};
        bool hovIslands = !m_showSettingsModal && CheckCollisionPointRec(mouse, btnIslands);
        std::string islandText = "Islands: " + std::string(m_selectedUseIslands ? "ON" : "OFF");
        drawButton(btnIslands, islandText.c_str(), hovIslands, m_selectedUseIslands ? ButtonStyle::Primary : ButtonStyle::Secondary);
        if (hovIslands && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            playClick();
            m_selectedUseIslands = !m_selectedUseIslands;
        }
        // ------------------------------------
    }

    Rectangle btnConn{px + (pw - 300.f) / 2.f, nextY, 300.f, 46.f};
    bool hovConn = !m_showSettingsModal && CheckCollisionPointRec(mouse, btnConn);
    drawButton(btnConn, m_isCreating ? "Connect & Create" : "Connect & Join", hovConn, ButtonStyle::Primary);
    if (hovConn && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !m_ipInput.empty()) {
        playClick();
        if (m_owner) {
            if (m_isCreating)
                // Pass m_selectedUseIslands to the controller
                m_owner->connectAndCreate(m_ipInput, 9000, m_selectedBoardSize, m_selectedUseIslands); 
            else
                m_owner->connectAndJoin(m_ipInput, 9000, m_codeInput);
        }
    }

    Rectangle btnBack{px + (pw - 300.f) / 2.f, nextY + 58.f, 300.f, 42.f};
    bool hovBack = !m_showSettingsModal && CheckCollisionPointRec(mouse, btnBack);
    drawButton(btnBack, "Back to Menu", hovBack);
    if (hovBack && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        playClickMenu();
        if (m_owner) m_owner->resetToMenu();
    }

    drawSettingsTriggerButton(40.0f, VIRTUAL_HEIGHT - 65.0f);
    const std::string currentIP = "IP: " + state.localIPAddress;
    drawTC(currentIP.c_str(), VIRTUAL_WIDTH / 2.0f, VIRTUAL_HEIGHT - 60.0f, 18, COL_TEXT_DIM);
}

void GraphicalView::renderLobbyWait(const ClientState& state) {
    const auto sub   = state.lobbySubState;
    const auto& code = state.lobbyCode;
    const auto& err  = state.lobbyError;
    const float cx = VIRTUAL_WIDTH / 2.0f, t = static_cast<float>(GetTime());

    const float pw = 560.0f, ph = 370.0f, py = 130.0f;
    Rectangle panel{(VIRTUAL_WIDTH - pw) / 2.0f, py, pw, ph};
    drawPanel(panel, 18, COL_PANEL, sub == LobbySubState::Error ? COL_BAD : COL_PANEL_EDGE);

    if (sub == LobbySubState::Connecting) {
        drawSpinner(Vector2{cx, py + 120}, 30, t, COL_ACCENT);
        drawTC("Connecting...", cx, py + 175, 26, COL_TEXT);
    } else if (sub == LobbySubState::ShowCode) {
        drawTC("LOBBY CREATED", cx, py + 28, 30, COL_TEXT);
        drawTC("Share this code with your opponent", cx, py + 74, 18, COL_TEXT_DIM);

        Rectangle codeBox{cx - 170, py + 108, 340, 96};
        fillRounded(codeBox, 14, COL_INPUT);
        strokeRounded(codeBox, 14, 2.0f, COL_ACCENT);
        drawTrackedC(code.c_str(), cx, codeBox.y + 18, 60, 10.0f, COL_WARN);

        drawSpinner(Vector2{cx - 130, py + 244}, 11, t, COL_ACCENT);
        drawTC("Waiting for opponent to join...", cx + 10, py + 233, 20, COL_TEXT_DIM);
    } else if (sub == LobbySubState::Waiting) {
        drawSpinner(Vector2{cx, py + 120}, 30, t, COL_ACCENT);
        drawTC("Joined! Waiting for game to start...", cx, py + 175, 24, COL_TEXT);
    } else if (sub == LobbySubState::Error) {
        drawTC("CONNECTION ERROR", cx, py + 90, 30, COL_BAD);
        drawTC(err.c_str(), cx, py + 145, 20, COL_TEXT_DIM);
    }

    Vector2 mouse = getVirtualMousePosition();
    Rectangle btnBack{cx - 120.f, py + ph - 72.f, 240.f, 44.f};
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
    const int n = board.size();
    std::vector<int> cells(n * n, static_cast<int>(CellState::Empty));
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
            cells[y * n + x] = static_cast<int>(board.getCell(x, y));
    drawGrid(startX, startY, cells, n, false, false, m_rainbowActive);
}

void GraphicalView::renderPlacement(const ClientState& state) {
    const bool inputOK = !m_showSettingsModal && !m_showExitConfirm;
    const float cx = VIRTUAL_WIDTH / 2.0f;
    Vector2 mouse = getVirtualMousePosition();

    Rectangle btnLeave{20.f, 20.f, 100.f, 35.f};
    bool hovLeave = inputOK && CheckCollisionPointRec(mouse, btnLeave);
    drawButton(btnLeave, "< Menu", hovLeave);
    if (hovLeave && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        playClick();
        m_showExitConfirm = true;
    }

    if (m_placementSent) {
        Rectangle p{cx - 280, VIRTUAL_HEIGHT / 2.0f - 90, 560, 180};
        drawPanel(p, 18);
        drawSpinner(Vector2{cx, p.y + 55}, 24, static_cast<float>(GetTime()), COL_WARN);
        drawTC("Fleet deployed - waiting for opponent...", cx, p.y + 105, 22, COL_WARN);
        return;
    }

    if (IsKeyPressed(KEY_R))
        m_placementOrientation = (m_placementOrientation == Orientation::Horizontal)
                                     ? Orientation::Vertical
                                     : Orientation::Horizontal;

    drawTitleText("FLEET DEPLOYMENT", cx, 22, 36, 6.0f, COL_TEXT);

    std::optional<ShipType> currentType;
    if (m_pendingPlacements.size() < standardFleet.size())
        currentType = standardFleet[m_pendingPlacements.size()];

    if (currentType) {
        Ship tmp(*currentType, m_placementOrientation);
        std::string msg = "Place your ";
        msg += tmp.name();
        msg += "  (length " + std::to_string(tmp.length()) + ")   -   [R] rotate";
        drawTC(msg.c_str(), cx, 78, 20, COL_WARN);
    } else {
        drawTC("All ships placed! Press Confirm to send.", cx, 78, 20, COL_GOOD);
    }

    const int n = m_localBoard.size();
    const int cell_size = cellSize(n);

    int gw = n * cell_size;
    int gx = (VIRTUAL_WIDTH - gw) / 2;
    int gy = 150;

    drawLocalBoard(gx, gy, m_localBoard);

    // Ghost preview
    if (currentType) {
        Ship preview(*currentType, m_placementOrientation);
        int hx = (int)(mouse.x - gx) / cell_size;
        int hy = (int)(mouse.y - gy) / cell_size;
        if (hx >= 0 && hx < n && hy >= 0 && hy < n) {
            bool valid = m_localBoard.canPlaceShip(preview, {hx, hy});
            Color ghost = valid ? Color{0, 220, 120, 140} : Color{235, 60, 60, 140};
            bool horiz = (m_placementOrientation == Orientation::Horizontal);
            for (int i = 0; i < preview.length(); ++i) {
                int px = horiz ? hx + i : hx, py = horiz ? hy : hy + i;
                if (px < n && py < n) {
                    Rectangle r{(float)(gx + px * cell_size + 2), (float)(gy + py * cell_size + 2), (float)cell_size - 4, (float)cell_size - 4};
                    fillRounded(r, 6, ghost);
                    strokeRounded(r, 6, 1.5f, WHITE);
                }
            }
            if (inputOK && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && valid) {
                auto ship = std::make_shared<Ship>(*currentType, m_placementOrientation);
                m_localBoard.placeShip(ship, {hx, hy});
                m_pendingPlacements.push_back({(int)*currentType, hx, hy, m_placementOrientation == Orientation::Horizontal ? 0 : 1});
            }
        }
    }

    // Fleet roster (left)
    {
        const float rowH = 54.0f;
        Rectangle p{90.0f, (float)gy - 34.0f, 270.0f, 56.0f + rowH * (float)standardFleet.size()};
        drawPanel(p, 14);
        drawT("FLEET", p.x + 20, p.y + 16, 18, COL_ACCENT);
        for (size_t i = 0; i < standardFleet.size(); ++i) {
            Ship s(standardFleet[i], Orientation::Horizontal);
            bool placed = (i < m_pendingPlacements.size()), current = (i == m_pendingPlacements.size());
            float ry = p.y + 50.0f + rowH * (float)i;

            if (current) {
                fillRounded(Rectangle{p.x + 8, ry - 4, p.width - 16, rowH - 6}, 8, Fade(COL_ACCENT, 0.14f));
                strokeRounded(Rectangle{p.x + 8, ry - 4, p.width - 16, rowH - 6}, 8, 1.5f, COL_ACCENT);
            }
            Color tc = placed ? COL_TEXT_DIM : COL_TEXT;
            const std::string shipName(s.name());
            drawT(shipName.c_str(), p.x + 20, ry + 2, 18, tc);
            for (int k = 0; k < s.length(); ++k)
                fillRounded(Rectangle{p.x + 20 + k * 17.0f, ry + 26, 15, 12}, 3,
                            placed ? COL_GOOD : (current ? COL_ACCENT : Color{70, 92, 114, 255}));

            if (placed) drawTR("DEPLOYED", p.x + p.width - 20, ry + 4, 14, COL_GOOD);
        }
    }

    // Command panel (right)
    {
        Rectangle p{(float)(gx + gw + 44), (float)gy - 34.0f, 230.0f, 272.0f};
        drawPanel(p, 14);
        drawT("COMMAND", p.x + 20, p.y + 16, 18, COL_ACCENT);

        Rectangle btnAuto{p.x + 25, p.y + 54, 180, 44};
        bool hovAuto = inputOK && CheckCollisionPointRec(mouse, btnAuto);
        drawButton(btnAuto, "Auto-Deploy", hovAuto);
        if (hovAuto && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            playClick();
            randomizeLocalFleet();
        }

        Rectangle btnClear{p.x + 25, p.y + 110, 180, 44};
        bool hovClear = inputOK && CheckCollisionPointRec(mouse, btnClear);
        drawButton(btnClear, "Clear", hovClear);
        if (hovClear && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            playClickMenu();
            resetPlacementState(m_localBoard.size(), state.islandMask);
        }

        if (m_pendingPlacements.size() == standardFleet.size()) {
            Rectangle btnConf{p.x + 25, p.y + 182, 180, 50};
            bool hovConf = inputOK && CheckCollisionPointRec(mouse, btnConf);
            drawButton(btnConf, "Confirm", hovConf, ButtonStyle::Primary);
            if (hovConf && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                playClick();
                if (m_owner && m_owner->sendPlacement(m_pendingPlacements))
                    m_placementSent = true;
            }
        } else {
            drawTC("Place all ships to confirm", p.x + p.width / 2.0f, p.y + 200, 15, COL_TEXT_DIM);
        }
    }

    // Orientation pill
    {
        std::string o = std::string("[R] Rotate:  ") +
                        (m_placementOrientation == Orientation::Horizontal ? "Horizontal" : "Vertical");
        float w = textW(o.c_str(), 18) + 40.0f;
        Rectangle pill{cx - w / 2.0f, (float)(gy + gw + 30), w, 36};
        bool hovPill = inputOK && CheckCollisionPointRec(mouse, pill);

        fillRounded(pill, 18, Fade(COL_ACCENT, hovPill ? 0.22f : 0.12f));
        strokeRounded(pill, 18, hovPill ? 2.0f : 1.5f, COL_ACCENT);
        drawTC(o.c_str(), cx, pill.y + 8, 18, COL_TEXT);

        if (hovPill && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            playClick();
            m_placementOrientation = (m_placementOrientation == Orientation::Horizontal)
                                        ? Orientation::Vertical
                                        : Orientation::Horizontal;
        }
    }

    drawSettingsTriggerButton(40.0f, VIRTUAL_HEIGHT - 65.0f);
}

void GraphicalView::drawGrid(int startX, int startY, const std::vector<int>& cells, int n, bool hideShips, bool isEnemy, bool rainbowActive) {
    const int cs = cellSize(n);
    const Vector2 mouse = getVirtualMousePosition();
    const float t = static_cast<float>(GetTime());
    const bool inputOK = !m_showSettingsModal && !m_showExitConfirm;
    const int gw = n * cs;
    Rectangle frame{(float)startX - 34.0f, (float)startY - 34.0f, (float)gw + 46.0f, (float)gw + 46.0f};
    drawPanel(frame, 12, Color{11, 22, 36, 245}, isEnemy ? Fade(COL_ACCENT, 0.7f) : COL_PANEL_EDGE);
    
    for (int i = 0; i < n; ++i) {
        char col[2] = {static_cast<char>('A' + i), 0};
        drawTC(col, startX + i * cs + cs / 2.0f, startY - 26.0f, 15, COL_TEXT_DIM);
        std::string row = std::to_string(i + 1);
        drawTC(row.c_str(), startX - 17.0f, startY + i * cs + (cs - 15) / 2.0f, 15, COL_TEXT_DIM);
    }
    
    auto valAt = [&](int x, int y) {
        int idx = y * n + x;
        return idx < (int)cells.size() ? cells[idx] : static_cast<int>(CellState::Empty);
    };
    
    // UPDATED: Ignore islands when identifying ships
    auto isShip = [&](int v) { 
        return v != (int)CellState::Empty && v != (int)CellState::Hit && 
               v != (int)CellState::Miss && v != (int)CellState::Island; 
    };
    
    for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
        Rectangle cell{(float)(startX + x * cs), (float)(startY + y * cs), (float)cs, (float)cs};
        int v = valAt(x, y);
        Vector2 center{cell.x + cs / 2.0f, cell.y + cs / 2.0f};

        // --- NEW: DRAW ISLANDS ---
        if (v == (int)CellState::Island) {
            // Base dark earthy green
            DrawRectangleRec(cell, Color{45, 70, 50, 255});
            
            // Jagged rock/tree shapes
            DrawCircleV({center.x - cs*0.1f, center.y + cs*0.1f}, cs * 0.35f, Color{30, 50, 35, 255});
            DrawCircleV({center.x + cs*0.1f, center.y + cs*0.15f}, cs * 0.30f, Color{30, 50, 35, 255});
            
            // Lighter highlights on top
            DrawCircleV({center.x - cs*0.05f, center.y - cs*0.1f}, cs * 0.20f, Color{70, 100, 70, 255});
            DrawCircleV({center.x + cs*0.15f, center.y - cs*0.05f}, cs * 0.15f, Color{70, 100, 70, 255});
        } else {
            // Normal water
            DrawRectangleRec(cell, ((x + y) & 1) ? COL_WATER_A : COL_WATER_B);
        }
        
        DrawRectangleLinesEx(cell, 1, COL_GRID);
        
        if (!hideShips && isShip(v)) {
            Rectangle hull{cell.x + 3, cell.y + 3, cell.width - 6, cell.height - 6};
            Color hullColor = Color{104, 126, 148, 255};
            if (rainbowActive) {
                constexpr float cycleSpeed = 0.4f;
                float hue = std::fmod((x * 37 + y * 53) * 0.08f + static_cast<float>(GetTime()) * cycleSpeed, 1.0f) * 360.0f;
                hullColor = ColorFromHSV(hue, 0.75f, 0.95f);
            }
            fillRounded(hull, 6, hullColor);
            if (!rainbowActive)
                fillRounded(Rectangle{hull.x + 3, hull.y + 3, hull.width - 6, 4}, 2, Fade(WHITE, 0.14f));
        }
        
        if (v == (int)CellState::Hit) {
            fillRounded(Rectangle{cell.x + 2, cell.y + 2, cell.width - 4, cell.height - 4}, 6, Color{120, 28, 34, 255});
            float pulse = 0.5f + 0.5f * std::sin(t * 6.0f + x * 1.3f + y * 0.7f);
            DrawCircleV(center, cs * 0.22f + pulse, COL_BAD);
            DrawCircleV(center, cs * 0.1f, COL_WARN);
        } else if (v == (int)CellState::Miss) {
            DrawRing(center, cs * 0.2f, cs * 0.24f, 0, 360, 24, Fade(COL_ACCENT, 0.55f));
            DrawCircleV(center, cs * 0.08f, Fade(WHITE, 0.85f));
        
        // UPDATED: Prevent crosshair hover from appearing on islands
        } else if (isEnemy && inputOK && v != (int)CellState::Island && CheckCollisionPointRec(mouse, cell)) {
            DrawRectangleRec(cell, Fade(COL_ACCENT, 0.22f));
            DrawRectangleLinesEx(cell, 2, COL_ACCENT);
        }
    }
}

void GraphicalView::handleBoardClicks(int ex, int ey, int n, const std::vector<int>& enemyBoard, bool isBotMatch) {
    if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return;
    const int cs = cellSize(n);
    Vector2 mouse = getVirtualMousePosition();
    int x = (int)(mouse.x - ex) / cs, y = (int)(mouse.y - ey) / cs;
    if (x < 0 || x >= n || y < 0 || y >= n) return;
    
    const int idx = y * n + x;
    if (idx < (int)enemyBoard.size()) {
        const CellState cell = static_cast<CellState>(enemyBoard[idx]);
        if (cell == CellState::Hit || cell == CellState::Miss) {
            updateNukeEasterEgg(x, y, isBotMatch);
            return;
        }
    }
    if (m_abilityMode == AbilityMode::None) {
        if (m_owner) m_owner->sendShot(x, y);
        AudioManager::instance().playSFX(SoundEffect::FireSalvo);
    } else if (m_abilityMode == AbilityMode::Sonar) {
        if (m_owner) m_owner->sendAbility((int)Protocol::AbilityType::Sonar, x, y);
        m_abilityMode = AbilityMode::None;
    } else if (m_abilityMode == AbilityMode::Torpedo) {
        if (m_owner) m_owner->sendAbility((int)Protocol::AbilityType::Torpedo, x, y, m_abilityOrientation == Orientation::Horizontal ? 0 : 1);
        m_abilityMode = AbilityMode::None;
    } else if (m_abilityMode == AbilityMode::BombingRun) {
        if (m_owner) m_owner->sendAbility((int)Protocol::AbilityType::BombingRun, x, y, m_abilityOrientation == Orientation::Horizontal ? 0 : 1);
        m_abilityMode = AbilityMode::None;
    }
}

void GraphicalView::renderBoards(const ClientState& state, int top, bool revealEnemy, Color enemyTitleColor, int& homeX, int& enemyX) {
    const int n = state.boardSize;
    const int gw = n * cellSize(n);
    homeX = VIRTUAL_WIDTH / 2 - gw - 50;
    enemyX = VIRTUAL_WIDTH / 2 + 50;

    drawTC("YOUR FLEET", homeX + gw / 2.0f, top - 70, 22, COL_TEXT);
    drawTC(revealEnemy ? "ENEMY FLEET" : "ENEMY WATERS", enemyX + gw / 2.0f, top - 70, 22, enemyTitleColor);
    drawGrid(homeX, top, state.yourBoard, n, false, false, m_rainbowActive);
    drawGrid(enemyX, top, state.enemyBoard, n, !revealEnemy, !revealEnemy);
}

void GraphicalView::renderGame(const ClientState& state) {
    const bool showAbilities = !state.isBotMatch;
    const bool inputOK = !m_showSettingsModal && !m_showExitConfirm;
    const bool myTurn = state.serverState == Protocol::UserState::YourTurn;
    const float cx = VIRTUAL_WIDTH / 2.0f, t = (float)GetTime();
    Vector2 mouse = getVirtualMousePosition();

    const bool nukeActive = (m_nukeTriggerTime >= 0.0f) && (static_cast<float>(GetTime()) - m_nukeTriggerTime <= NUKE_EXPLOSION_DURATION);
    const char* displayMessage = nukeActive ? "USED WEAPONS OF MASS DESTRUCTION" : state.statusMessage.c_str();
    Color statusColor = nukeActive ? COL_BAD : (myTurn ? COL_GOOD : COL_WARN);
    float statusW = std::max(260.0f, textW(displayMessage, 22) + 70.0f);
    Rectangle status{cx - statusW / 2, 22, statusW, 42};
    fillRounded(status, 21, Fade(statusColor, 0.14f));
    strokeRounded(status, 21, 1.5f, statusColor);
    drawTC(displayMessage, cx, status.y + 10, 22, statusColor);

    const int n = state.boardSize;
    const int cs = cellSize(n), gw = n * cs;
    const int gy = 160;
    int hgx, egx;
    renderBoards(state, gy, false, myTurn ? COL_ACCENT : COL_TEXT, hgx, egx);

    // Nuke easter egg: oversized explosion overlay, drawn on top of the enemy board.
    renderNukeExplosion(egx, gy, cs);

    if (state.lastAbilityType == (int)Protocol::AbilityType::Sonar && state.lastAbilityX != -1) {
        bool iShot = state.lastShooter == state.localPlayerIdx;
        int bx = iShot ? egx : hgx;
        float pulse = (std::sin(t * 4.0f) + 1.0f) / 2.0f;
        Color sonar = Fade(COL_WARN, 0.4f + 0.6f * pulse);
        for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
            int x = state.lastAbilityX + dx, y = state.lastAbilityY + dy;
            if (x >= 0 && x < n && y >= 0 && y < n) {
                Rectangle cell{(float)(bx + x * cs), (float)(gy + y * cs), (float)cs, (float)cs};
                DrawRectangleRec(cell, Fade(sonar, 0.2f)); DrawRectangleLinesEx(cell, 2, sonar);
            }
        }
    }
    if (inputOK && myTurn) {
        if (showAbilities) {
            if (IsKeyPressed(KEY_SPACE) && abilityAvailable(state, Protocol::AbilityType::Sonar)) m_abilityMode = m_abilityMode == AbilityMode::Sonar ? AbilityMode::None : AbilityMode::Sonar;
            if (IsKeyPressed(KEY_T) && abilityAvailable(state, Protocol::AbilityType::Torpedo)) m_abilityMode = m_abilityMode == AbilityMode::Torpedo ? AbilityMode::None : AbilityMode::Torpedo;
            if (IsKeyPressed(KEY_B) && abilityAvailable(state, Protocol::AbilityType::BombingRun)) m_abilityMode = m_abilityMode == AbilityMode::BombingRun ? AbilityMode::None : AbilityMode::BombingRun;
            if ((m_abilityMode == AbilityMode::Torpedo || m_abilityMode == AbilityMode::BombingRun) && IsKeyPressed(KEY_R))
                m_abilityOrientation = m_abilityOrientation == Orientation::Horizontal ? Orientation::Vertical : Orientation::Horizontal;
            if (IsKeyPressed(KEY_ESCAPE)) m_abilityMode = AbilityMode::None;
        }
        handleBoardClicks(egx, gy, n, state.enemyBoard, state.isBotMatch);
        if (showAbilities) {
            int hx = (int)(mouse.x - egx) / cs, hy = (int)(mouse.y - gy) / cs;
            if (hx >= 0 && hx < n && hy >= 0 && hy < n) {
                auto preview = [&](int x, int y, Color color) {
                    if (x < 0 || x >= n || y < 0 || y >= n) return;
                    Rectangle r{(float)(egx + x * cs), (float)(gy + y * cs), (float)cs, (float)cs};
                    DrawRectangleRec(r, Fade(color, 0.18f)); DrawRectangleLinesEx(r, 2, color);
                };
                if (m_abilityMode == AbilityMode::Sonar) {
                    for (int dy=-1;dy<=1;++dy) for(int dx=-1;dx<=1;++dx) preview(hx+dx,hy+dy,COL_WARN);
                } else if (m_abilityMode == AbilityMode::Torpedo) {
                    for(int i=0;i<n;++i) preview(m_abilityOrientation==Orientation::Horizontal?i:hx,m_abilityOrientation==Orientation::Vertical?i:hy,COL_BAD);
                } else if (m_abilityMode == AbilityMode::BombingRun) {
                    for(int i=0;i<3;++i) preview(m_abilityOrientation==Orientation::Horizontal?hx+i:hx,m_abilityOrientation==Orientation::Vertical?hy+i:hy,ORANGE);
                }
            }
        }
    } else if (!myTurn) m_abilityMode = AbilityMode::None;

    // --- ABILITY BAR ---
    if (showAbilities) {
        const int barY = gy + gw + 28;
        const float cardW = 190.0f, cardH = 60.0f, gap = 20.0f;
        const float totalW = cardW * 3 + gap * 2;
        const float startX = (VIRTUAL_WIDTH - totalW) / 2.0f;

        // Helper to check if a ship is still alive on the board (not hit/sunk)
        auto isShipAlive = [&](CellState shipCell) {
            for (int val : state.yourBoard) if (val == static_cast<int>(shipCell)) return true;
            return false;
        };
        auto abilityCard = [&](Rectangle r, const char* name, const char* hotkey, int charges, bool shipAlive,
                            const char* shipName, bool avail, bool active, Color accent) -> bool {
            bool hovered = inputOK && avail && myTurn && CheckCollisionPointRec(mouse, r);
            bool disabled = !avail;

            Color fill = active ? mixColor(Color{15, 29, 45, 255}, accent, 0.30f)
                                : (hovered ? Color{28, 52, 76, 255} : Color{15, 29, 45, 255});
            fillRounded(Rectangle{r.x, r.y + 4, r.width, r.height}, 12, Color{0, 0, 0, 90});
            fillRounded(r, 12, fill);
            Color edge = disabled ? Color{45, 60, 76, 255} : (active || hovered ? accent : Fade(accent, 0.55f));
            strokeRounded(r, 12, active ? 2.5f : 1.5f, edge);

            // hotkey badge
            float bw = std::max(26.0f, textW(hotkey, 14) + 14.0f);
            Rectangle badge{r.x + 12, r.y + 12, bw, 22};
            fillRounded(badge, 6, disabled ? Color{30, 42, 56, 255} : Fade(accent, 0.25f));
            drawTC(hotkey, badge.x + bw / 2.0f, badge.y + 4, 14, disabled ? COL_TEXT_DIM : COL_TEXT);

            std::string title = active ? std::string("Cancel") : name;
            drawT(title.c_str(), badge.x + bw + 10, r.y + 12, 19, disabled ? COL_TEXT_DIM : COL_TEXT);

            std::string sub;
            Color subC = COL_TEXT_DIM;
            if (!shipAlive) {
                sub = std::string(shipName) + " sunk";
                subC = COL_BAD;
            } else if (charges <= 0) {
                sub = "Used";
            } else {
                sub = "Charges: " + std::to_string(charges);
                subC = accent;
            }
            drawT(sub.c_str(), r.x + 14, r.y + 37, 16, subC);

            return hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        };

        const int sonarCharges = static_cast<int>(state.abilityCharges.size()) > 0 ? state.abilityCharges[0] : 0;
        const int torpCharges = static_cast<int>(state.abilityCharges.size()) > 1 ? state.abilityCharges[1] : 0;
        const int bombCharges = static_cast<int>(state.abilityCharges.size()) > 2 ? state.abilityCharges[2] : 0;
        const bool sonarActive = (m_abilityMode == AbilityMode::Sonar);
        const bool torpActive = (m_abilityMode == AbilityMode::Torpedo);
        const bool bombActive = (m_abilityMode == AbilityMode::BombingRun);
        
        if (abilityCard(Rectangle{startX, (float)barY, cardW, cardH}, "Sonar", "SPACE", sonarCharges,
                        isShipAlive(CellState::Destroyer), "Destroyer",
                        abilityAvailable(state, Protocol::AbilityType::Sonar), sonarActive, COL_WARN)) {
            m_abilityMode = sonarActive ? AbilityMode::None : AbilityMode::Sonar;
            AudioManager::instance().playSFX(SoundEffect::ButtonClick);
        }
        if (abilityCard(Rectangle{startX + cardW + gap, (float)barY, cardW, cardH}, "Torpedo", "T", torpCharges,
                        isShipAlive(CellState::Submarine), "Submarine",
                        abilityAvailable(state, Protocol::AbilityType::Torpedo), torpActive, COL_BAD)) {
            m_abilityMode = torpActive ? AbilityMode::None : AbilityMode::Torpedo;
            AudioManager::instance().playSFX(SoundEffect::ButtonClick);
        }
        if (abilityCard(Rectangle{startX + (cardW + gap) * 2, (float)barY, cardW, cardH}, "Bombing", "B", bombCharges,
                        isShipAlive(CellState::Carrier), "Carrier",
                        abilityAvailable(state, Protocol::AbilityType::BombingRun), bombActive, ORANGE)) {
            m_abilityMode = bombActive ? AbilityMode::None : AbilityMode::BombingRun;
            AudioManager::instance().playSFX(SoundEffect::ButtonClick);
        }

        // orientation indicator
        if (torpActive || bombActive) {
            const char* rotStr = (m_abilityOrientation == Orientation::Horizontal) ? "[R] Horizontal" : "[R] Vertical";
            float w = textW(rotStr, 17) + 30.0f;
            Rectangle pill{startX + totalW + 24, barY + (cardH - 34) / 2.0f, w, 34};
            fillRounded(pill, 17, Fade(COL_ACCENT, 0.12f));
            strokeRounded(pill, 17, 1.5f, COL_ACCENT);
            drawTC(rotStr, pill.x + w / 2.0f, pill.y + 8, 17, COL_TEXT);
        }
    }

    if (showAbilities) {
        drawTC("Click enemy waters to fire   |   SPACE / T / B: abilities   |   R: rotate   |   ESC: cancel", cx, VIRTUAL_HEIGHT - 28, 15, COL_TEXT_DIM);
    } else {
        drawTC("Click enemy waters to fire", cx, VIRTUAL_HEIGHT - 28, 15, COL_TEXT_DIM);
    }

    // --- MENU BUTTON
    Rectangle btnLeave{20.f, 20.f, 100.f, 35.f};
    bool hovLeave = inputOK && CheckCollisionPointRec(mouse, btnLeave);
    drawButton(btnLeave, "< Menu", hovLeave);
    if (hovLeave && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        playClick();
        m_showExitConfirm = true;
    }

    // --- SETTINGS BUTTON
    drawSettingsTriggerButton(40.0f, VIRTUAL_HEIGHT - 65.0f);
}

void GraphicalView::renderGameOver(const ClientState& state) {
    const bool won = (state.serverState == Protocol::UserState::Victory);
    const char* headline = won ? "VICTORY!" : "DEFEAT";
    
    const Color tone = won ? COL_GOOD : COL_BAD;
    const float cx = VIRTUAL_WIDTH / 2.0f;

    drawTitleText(headline, cx, 24, 52, 8.0f, tone);
    drawTC("Final fleet positions", cx, 84, 20, COL_TEXT_DIM);

    const int top = 160;
    int left, right;
    renderBoards(state, top, true, COL_TEXT, left, right);

    const int gw = state.boardSize * cellSize(state.boardSize);
    Rectangle btnMenu{cx - 110.f, top + gw + 48.f, 220.f, 50.f};
    bool hovMenu = CheckCollisionPointRec(getVirtualMousePosition(), btnMenu);
    drawButton(btnMenu, "Back to Menu", hovMenu, ButtonStyle::Primary);
    if (hovMenu && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        playClickMenu();
        if (m_owner) m_owner->resetToMenu();
    }
}

bool GraphicalView::renderNukeExplosion(int originX, int originY, int cs) {
    if (m_nukeTriggerTime < 0.0f) return false;

    const float elapsed = static_cast<float>(GetTime()) - m_nukeTriggerTime;
    if (elapsed > NUKE_EXPLOSION_DURATION) {
        m_nukeTriggerTime = -1.0f;
        m_nukeClickX = m_nukeClickY = -1;
        return false;
    }

    const float u = elapsed / NUKE_EXPLOSION_DURATION; // 0..1 progress
    const Vector2 center{
        originX + m_nukeClickX * cs + cs / 2.0f,
        originY + m_nukeClickY * cs + cs / 2.0f
    };

    const Color NUKE_WHITE  {255, 252, 240, 255};
    const Color NUKE_YELLOW {255, 212, 77,  255};
    const Color NUKE_ORANGE {255, 134, 58,  255};
    const Color NUKE_RED    {217, 56,  41,  255};
    // const Color NUKE_CRIMSON{115, 24,  24,  255};

    const float maxRadius = cs * 2.5f; // ~5x5 cells across at full size

    auto hash01 = [](int i) {
        float x = std::sin(static_cast<float>(i) * 12.9898f) * 43758.5453f;
        return x - std::floor(x);
    };

    // Punchy ease-out growth, reached a bit before mid-animation.
    const float growT = std::clamp(u / 0.28f, 0.0f, 1.0f);
    const float grow = 1.0f - std::pow(1.0f - growT, 3.0f);
    const float bodyRadius = maxRadius * grow;

    // Everything fades out over the back half of the animation.
    const float fadeT = std::clamp((u - 0.45f) / 0.55f, 0.0f, 1.0f);
    const float fade = 1.0f - fadeT;

    // white flash at start
    if (u < 0.1f) {
        float flashFade = 1.0f - (u / 0.1f);
        DrawCircleV(center, maxRadius * 1.15f, Fade(NUKE_WHITE, flashFade * 0.85f));
    }

    // shockwave rings
    for (int ring = 0; ring < 2; ++ring) {
        float ringU = std::clamp(u - ring * 0.15f, 0.0f, 1.0f);
        float ringR = maxRadius * (0.5f + 1.4f * ringU);
        float ringFade = (1.0f - ringU) * fade;
        if (ringFade > 0.02f)
            DrawRing(center, ringR - 5.0f, ringR, 0, 360, 72, Fade(NUKE_RED, ringFade * 0.45f));
    }

    // layered cartoon fireball blob
    const int blobLobes = 6;
    for (int i = 0; i < blobLobes; ++i) {
        float j = hash01(i + 100);
        float angle = (360.0f / blobLobes) * static_cast<float>(i) + j * 20.0f;
        float rad = angle * DEG2RAD;
        float off = bodyRadius * 0.22f * (0.7f + j * 0.6f);
        Vector2 p{center.x + std::cos(rad) * off, center.y + std::sin(rad) * off};
        DrawCircleV(p, bodyRadius * (0.55f + j * 0.15f), Fade(NUKE_RED, fade));
    }
    DrawCircleV(center, bodyRadius * 0.78f, Fade(NUKE_ORANGE, fade));
    DrawCircleV(center, bodyRadius * 0.5f,  Fade(NUKE_YELLOW, fade));
    DrawCircleV(center, bodyRadius * 0.26f, Fade(NUKE_WHITE, fade));

    // flying debris particles
    const int particleCount = 12;
    for (int i = 0; i < particleCount; ++i) {
        float j = hash01(i + 200);
        float angle = (360.0f / particleCount) * static_cast<float>(i) + (j - 0.5f) * 24.0f;
        float rad = angle * DEG2RAD;
        float speed = maxRadius * (0.9f + j * 0.8f);
        float travel = std::min(u * 1.4f, 1.0f);
        float dist = speed * travel;
        float drop = 60.0f * travel * travel; // slight arc downward, cartoon gravity

        Vector2 p{center.x + std::cos(rad) * dist, center.y + std::sin(rad) * dist + drop};
        float pFade = fade * (1.0f - travel * 0.3f);
        float pSize = (2.5f + j * 3.0f) * (1.0f - 0.4f * travel);
        Color pCol = (i % 2 == 0) ? NUKE_YELLOW : NUKE_RED;
        if (pFade > 0.02f && pSize > 0.3f)
            DrawCircleV(p, pSize, Fade(pCol, pFade));
    }

    return true; // still active: caller should override the status message
}
