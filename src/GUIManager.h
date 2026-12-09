#ifndef GUI_MANAGER_H
#define GUI_MANAGER_H

#include <SFML/Graphics.hpp>
#include "../modules/MyString.h"
#include "../modules/DynamicArray.h"
#include "AppController.h"

// ============================================================================
// GUIManager.h — Compact 2-Tab SFML 3.0.2 GUI ("Clean Textbook Edition")
// Views:
//   0 = Search Workspace (Input + Trie Autocomplete + Stack < Back +
//       Starter Query Chips + Synthesis + Top-10 BM25 Hits + [t-1,t,t+1])
//   1 = Graph Explorer (2-Ring Concentric BFS + Dijkstra Shortest Path)
// Theme: Light Editorial (Warm Alabaster, Crisp White Cards, Cobalt/Coral/Emerald/Amber)
// Zero STL containers used.
// ============================================================================

struct ClickRect {
    float x;
    float y;
    float w;
    float h;

    ClickRect() : x(0.0f), y(0.0f), w(0.0f), h(0.0f) {}
    ClickRect(float px, float py, float pw, float ph) : x(px), y(py), w(pw), h(ph) {}

    bool contains(float mx, float my) const {
        return w > 0.0f && h > 0.0f && mx >= x && mx <= (x + w) && my >= y && my <= (y + h);
    }
};

struct ThemePalette {
    sf::Color bg;
    sf::Color dotGrid;
    sf::Color surface;
    sf::Color surfaceAlt;
    sf::Color border;
    sf::Color borderStrong;
    sf::Color text;
    sf::Color muted;
    sf::Color coral;
    sf::Color coralBg;
    sf::Color blue;
    sf::Color blueBg;
    sf::Color green;
    sf::Color greenBg;
    sf::Color amber;
    sf::Color amberBg;
    sf::Color red;
    sf::Color shadow;
};

class GUIManager {
private:
    unsigned int winW;
    unsigned int winH;

    sf::RenderWindow window;
    sf::Font uiFont;
    sf::Font monoFont;
    bool fontLoaded;
    bool monoLoaded;

    AppController& app;

    // View & Switch Animation
    int activeView;            // 0 = Search, 1 = Graph
    float geminiAnim;          // 0.0f..1.0f smooth switch state

    // Search Controls, Popovers & Scroll
    MyString inputBuffer;
    MyString selectedTeamMode; // "AUTO", "ALL", or one of 7 teams
    bool searchFocused;
    bool teamMenuOpen;
    DynamicArray<MyString> suggestions;
    MyString autocompleteToken;
    int hoveredSuggestion;

    float hitsScrollY;
    float hitsContentH;
    float hitsViewTop;
    float hitsViewBottom;
    float hitsSplitX;

    float ctxScrollY;
    float ctxContentH;

    MyString toastMessage;
    float toastTimer;
    float caretTimer;

    // Background Dot Grid
    sf::VertexArray dotGridVerts;
    unsigned int dotGridBuiltW;
    unsigned int dotGridBuiltH;

    // Top Navigation Hitboxes
    ClickRect logoRect;
    ClickRect tabRects[2];
    ClickRect geminiSwitchRect;

    // Tab 1: Search Hitboxes
    ClickRect teamDropRect;
    ClickRect inputRect;
    ClickRect clearBtnRect;
    ClickRect searchBtnRect;
    ClickRect backBtnRect;
    DynamicArray<ClickRect> presetChipRects;
    DynamicArray<ClickRect> teamOptionRects;
    DynamicArray<MyString> teamOptions;
    DynamicArray<ClickRect> suggestionRects;

    ClickRect listenBtnRect;
    ClickRect stopVoiceBtnRect;
    ClickRect inspectGraphBtnRect;
    ClickRect speakContextBtnRect;
    ClickRect stopContextBtnRect;
    DynamicArray<ClickRect> hitCardRects;

    // Tab 2: Graph Explorer Hitboxes
    DynamicArray<ClickRect> graphNodeRects;
    DynamicArray<int> graphNodeIds;
    DynamicArray<ClickRect> graphRecRects;
    DynamicArray<int> graphRecIds;
    DynamicArray<ClickRect> graphTeamChipRects;
    DynamicArray<int> graphTeamChipIds;
    int hoveredGraphNodeIdx;

    static void enableWindowsDpiAwareness();
    ThemePalette getPalette() const;
    void rebuildDotGrid();
    void populateTeamOptions();

    void drawRoundedRect(float x, float y, float w, float h, float radius,
                         sf::Color fill, sf::Color outline, float thickness = 1.0f);
    void drawElevatedCard(float x, float y, float w, float h, float radius,
                          sf::Color fill, sf::Color outline, float thickness = 1.0f);
    void drawPill(const MyString& label, float x, float y, float h,
                  sf::Color bg, sf::Color outline, sf::Color fg,
                  unsigned int fontSize = 11, float padX = 11.0f,
                  bool withDot = false, sf::Color dotCol = sf::Color::Green);
    void drawCrispVectorLogo(float x, float y, float size);
    void drawText(const MyString& str, float x, float y, unsigned int size,
                  sf::Color color, bool useMono = false, bool bold = false);
    float measureTextWidth(const MyString& str, unsigned int size,
                           bool useMono = false, bool bold = false) const;
    MyString wrapTextManual(const MyString& text, const sf::Font& f,
                            unsigned int charSize, float maxWidth,
                            bool bold = false) const;

    void applySuggestion(int idx);
    void triggerSearch(const MyString& query, const MyString& teamMode, bool asyncLlm = true);

    void handleMouseClick(float mx, float my, bool isRightClick = false);
    void handleMouseScroll(float mx, float my, float delta);
    void handleEvents();
    void renderFrame();

    void drawTopNavBar(const ThemePalette& p, float mx, float my);
    void drawSearchTab(const ThemePalette& p, float mx, float my);
    void drawSynthesisCard(const ThemePalette& p, float x, float y, float w,
                           float mx, float my, float& outNextY);
    void drawGraphTab(const ThemePalette& p, float mx, float my);
    void drawPopovers(const ThemePalette& p, float mx, float my);

public:
    explicit GUIManager(AppController& controller);

    bool initWindow(bool fixedScreenshotSize = false);
    void run();
    bool captureScreenshot(const MyString& outputPath);
    void setActiveTab(int tabIdx);
};

#endif // GUI_MANAGER_H
