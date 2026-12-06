#ifndef GUI_MANAGER_H
#define GUI_MANAGER_H

#include <SFML/Graphics.hpp>
#include "../modules/MyString.h"
#include "../modules/DynamicArray.h"
#include "AppController.h"

// ============================================================================
// GUIManager.h — Full-Featured CS-216 Project #2 SFML 3.0.2 Studio UI
// Modes:
//   0 = Search (Bento Hero + Detailed Trace + Synthesized Answer + Raw Ranked Cards)
//   1 = Pre-Brief (Dedicated Any-Team Pre-Meeting Briefing Panel quarantining last meeting)
//   2 = Graph Explorer (Spacious 2-Ring BFS + Dijkstra WeightedGraph Canvas)
//   3 = History Panel (Live DoublyLinkedList + Back/Forward Stack Inspector & Replay)
// Plus: Global Screen & Dot-Grid Zoom (0.85x..1.25x), Smooth Animated Gemini
//       Switch, Full-Meeting Raw Evidence Canvas Drawer, and SAPI Voice TTS.
// Strictly Zero-STL.
// ============================================================================

struct ClickRect {
    float x;
    float y;
    float w;
    float h;

    ClickRect() : x(0), y(0), w(0), h(0) {}
    ClickRect(float px, float py, float pw, float ph) : x(px), y(py), w(pw), h(ph) {}

    bool contains(float mx, float my) const {
        return mx >= x && mx <= (x + w) && my >= y && my <= (y + h);
    }
};

struct ThemePalette {
    sf::Color bg;
    sf::Color dotGrid;
    sf::Color surface;
    sf::Color surfaceAlt;
    sf::Color drawerBg;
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
    sf::Color redBg;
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

    // Modes & Global Zoom / Animation
    int activeView;       // 0=Search, 1=Pre-Brief, 2=Graph, 3=History
    bool darkTheme;
    bool heroMode;
    bool drawerOpen;
    int drawerTab;        // 0=Full Raw Transcript, 1=Benchmarks
    bool traceExpanded;
    bool showAllRawResults;
    bool briefTeamMenuOpen;
    float uiScale;        // Global zoom: 0.85f, 1.0f, 1.15f, 1.25f
    float geminiAnim;     // Smooth 0.0f..1.0f slider state for Gemini switch

    // Input, Popovers & Scroll
    MyString inputBuffer;
    MyString selectedTeamMode; // "AUTO", "ALL", or any team
    bool searchFocused;
    bool teamMenuOpen;
    DynamicArray<MyString> suggestions;
    MyString autocompleteToken;
    int hoveredSuggestion;

    float mainScrollY;
    float mainContentH;
    float briefScrollY;
    float briefContentH;
    float drawerScrollY;
    float drawerContentH;
    float historyScrollY;
    float historyContentH;
    MyString toastMessage;
    float toastTimer;
    float caretTimer;

    // Raw Full-Meeting Transcript Cache for Evidence Drawer
    MyString loadedRawMeetingId;
    DynamicArray<TurnNode*> fullMeetingTurns;
    int lastCenteredTurnId;

    sf::VertexArray dotGridVerts;
    bool dotGridBuiltForDark;
    unsigned int dotGridBuiltW;
    unsigned int dotGridBuiltH;
    float dotGridBuiltScale;

    // Top Nav Hitboxes
    ClickRect logoHomeRect;
    ClickRect modeTabRects[4];
    ClickRect zoomMinusRect;
    ClickRect zoomPlusRect;
    ClickRect geminiSwitchRect;
    ClickRect quarantinePillRect;
    ClickRect themePillRect;
    ClickRect canvasPillRect;

    // Search Mode Hitboxes
    ClickRect homePillRect;
    ClickRect backPillRect;
    ClickRect forwardPillRect;
    DynamicArray<ClickRect> bentoCardRects;
    DynamicArray<ClickRect> extraPresetRects;
    ClickRect traceToggleRect;
    ClickRect listenBtnRect;
    ClickRect stopVoiceBtnRect;
    ClickRect openCanvasBtnRect;
    ClickRect openGraphBtnRect;
    ClickRect openBriefBtnRect;
    ClickRect toggleAllResultsRect;
    ClickRect zoomPresetRects[3];
    DynamicArray<ClickRect> citationPillRects;
    DynamicArray<ClickRect> rawResultCardRects;

    // Pre-Brief Mode Hitboxes
    ClickRect briefTeamDropRect;
    DynamicArray<ClickRect> briefTeamRects;
    ClickRect briefGenBtnRect;
    ClickRect briefListenBtnRect;
    ClickRect briefStopBtnRect;
    DynamicArray<ClickRect> briefEvidenceRects;

    // Graph Explorer Mode Hitboxes
    DynamicArray<ClickRect> graphExplorerNodeRects;
    DynamicArray<int> graphExplorerNodeIds;
    DynamicArray<ClickRect> graphSidebarRecRects;
    DynamicArray<int> graphSidebarRecIds;
    DynamicArray<ClickRect> graphMeetingChipRects;
    DynamicArray<int> graphMeetingChipIds;
    int hoveredGraphNodeIdx;

    // History Mode Hitboxes
    ClickRect histUndoRect;
    ClickRect histRedoRect;
    ClickRect histClearRect;
    DynamicArray<ClickRect> histRowRects;
    DynamicArray<HistoryRecord> cachedHistoryRecords;

    // Drawer Hitboxes
    ClickRect drawerCloseRect;
    ClickRect drawerTabRects[2];
    ClickRect drawerRunBenchRect;
    ClickRect drawerJumpMatchRect;
    DynamicArray<ClickRect> drawerHitChipRects;

    // Bottom Dock Hitboxes
    ClickRect teamDropRect;
    ClickRect dockInputRect;
    ClickRect dockClearRect;
    ClickRect sendBtnRect;
    DynamicArray<ClickRect> teamOptionRects;
    DynamicArray<MyString> teamOptions;
    DynamicArray<ClickRect> suggestionRects;

    static void enableWindowsDpiAwareness();
    ThemePalette getPalette() const;
    void rebuildDotGrid();
    void populateTeamOptions();

    float s(float val) const { return val * uiScale; }
    unsigned int sf(unsigned int baseSz) const {
        unsigned int v = static_cast<unsigned int>(static_cast<float>(baseSz) * uiScale + 0.5f);
        if (v < 9u) v = 9u;
        return v;
    }

    void drawRoundedRect(float x, float y, float w, float h, float radius,
                         sf::Color fill, sf::Color outline, float thickness = 1.0f);
    void drawPill(const MyString& label, float x, float y, float h,
                  sf::Color bg, sf::Color outline, sf::Color fg,
                  unsigned int fontSize = 12, float padX = 12.0f,
                  bool withDot = false, sf::Color dotCol = sf::Color::Green);
    void drawCrispVectorLogo(float x, float y, float size);
    void drawText(const MyString& str, float x, float y, unsigned int size,
                  sf::Color color, bool useMono = false, bool bold = false);
    float measureTextWidth(const MyString& str, unsigned int size,
                           bool useMono = false, bool bold = false) const;
    MyString wrapTextManual(const MyString& text, const sf::Font& f,
                            unsigned int charSize, float maxWidth,
                            bool bold = false) const;

    void adjustZoom(float delta);
    void applySuggestion(int idx);
    void triggerSearch(const MyString& query, const MyString& teamMode,
                       bool openDrawerAfter = false, bool asyncLlm = true);
    void refreshDrawerTranscript(bool autoCenterOnMatch = true);

    float getDrawerWidth() const;
    float getMainAreaWidth() const;
    float getDockY() const;
    float getTopBarH() const { return s(56.0f); }

    void handleMouseClick(float mx, float my, bool isRightClick = false);
    void handleMouseScroll(float mx, float my, float delta);
    void handleEvents();
    void renderFrame();

    void drawTopNavBar(const ThemePalette& p, float mx, float my);
    void drawHeroBento(const ThemePalette& p, float areaX, float areaW, float mx, float my);
    void drawSearchConversation(const ThemePalette& p, float areaX, float areaW, float mx, float my);
    void drawBriefingMode(const ThemePalette& p, float areaX, float areaW, float mx, float my);
    void drawGraphExplorerMode(const ThemePalette& p, float areaX, float areaW, float mx, float my);
    void drawHistoryMode(const ThemePalette& p, float areaX, float areaW, float mx, float my);
    void drawEvidenceDrawer(const ThemePalette& p, float mx, float my);
    void drawBottomSearchDock(const ThemePalette& p, float areaX, float areaW, float mx, float my);
    void drawPopovers(const ThemePalette& p, float areaX, float areaW, float mx, float my);

public:
    explicit GUIManager(AppController& controller);

    bool initWindow(bool fixedScreenshotSize = false);
    void run();
    bool captureScreenshot(const MyString& outputPath);
    void setCaptureState(int viewMode, bool isHero, bool isDark, bool isDrawerOpen, int drawerTabIdx = 0);
};

#endif // GUI_MANAGER_H
