#ifndef GUI_MANAGER_H
#define GUI_MANAGER_H

#include <SFML/Graphics.hpp>
#include "../modules/MyString.h"
#include "../modules/DynamicArray.h"
#include "AppController.h"

// ============================================================================
// GUIManager.h — 2-Tab SFML 3.0.2 GUI (Light Editorial, Zero-STL, Zero-LLM)
// Views:
//   0 = Conversational Search (Empty Hero + Starter Chips,
//       Scrollable Q&A Feed, Default-Collapsed Thinking/Retrieval Trace,
//       Sticky Bottom Composer + Upward-Opening Popovers)
//   1 = Interactive Semantic Graph Explorer (2-Row Toolbar, 27-Node Clustered
//       Layout, Deduplicated Edges, Pan/Zoom, Team & Weight Filters,
//       Click-to-Inspect, Dijkstra MinHeap, BFS Queue, Search Jump)
// Theme: Light Editorial (#F6F4EF Alabaster, #FFFFFF Cards, Coral/Blue/Emerald/Amber)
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

struct ConvHitRect {
    int convIdx;
    int hitIdx;
    ClickRect rect;

    ConvHitRect() : convIdx(-1), hitIdx(-1) {}
    ConvHitRect(int c, int h, const ClickRect& r) : convIdx(c), hitIdx(h), rect(r) {}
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

    // Active View: 0 = Search, 1 = Graph
    int activeView;

    // Tab 1: Conversational Search State & Popovers
    MyString inputBuffer;
    MyString selectedTeamMode; // "AUTO", "ALL", or one of 7 teams
    bool searchFocused;
    bool teamMenuOpen;
    bool startersMenuOpen;
    DynamicArray<MyString> suggestions;
    MyString autocompleteToken;
    int hoveredSuggestion;

    float conversationScrollY;
    float conversationContentH;
    float convViewTop;
    float convViewBottom;
    bool scrollToLatestPending;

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

    // Tab 1: Sticky Bottom Composer & Popover Hitboxes
    ClickRect composerBarRect;
    ClickRect teamDropRect;
    ClickRect inputRect;
    ClickRect inputClearIconRect;
    ClickRect clearChatBtnRect;
    ClickRect searchBtnRect;
    ClickRect backBtnRect;
    ClickRect startersToggleRect;

    DynamicArray<ClickRect> presetChipRects;
    DynamicArray<ClickRect> starterPopChipRects;
    DynamicArray<ClickRect> teamOptionRects;
    DynamicArray<MyString> teamOptions;
    DynamicArray<ClickRect> suggestionRects;

    // Tab 1: Per-Turn Conversation Feed Hitboxes
    DynamicArray<ConvHitRect> traceToggleRects;
    DynamicArray<ConvHitRect> traceEvidenceRects;
    DynamicArray<ConvHitRect> traceSpeakCtxRects;
    DynamicArray<ConvHitRect> traceStopCtxRects;
    DynamicArray<ConvHitRect> traceInspectGraphRects;
    DynamicArray<ConvHitRect> answerListenRects;
    DynamicArray<ConvHitRect> answerStopRects;
    DynamicArray<ConvHitRect> answerInspectGraphRects;

    // Tab 2: Interactive Graph Explorer State & Hitboxes
    MyString selectedGraphTeam; // "ALL" or one of 7 teams
    double minGraphWeight;      // 0.0, 15.0, 25.0, 35.0
    float graphZoom;            // clamped 0.55f .. 2.60f
    float graphPanX;
    float graphPanY;
    bool isPanningGraph;
    bool panDragged;
    float panStartMouseX;
    float panStartMouseY;
    float panLastMouseX;
    float panLastMouseY;
    bool pickDijkstraTargetMode;
    int hoveredGraphNodeIdx;

    ClickRect graphCanvasRect;
    ClickRect graphZoomOutRect;
    ClickRect graphZoomResetRect;
    ClickRect graphZoomInRect;
    ClickRect graphSearchJumpRect;
    ClickRect graphSetTargetBtnRect;

    float graphSideScrollY;
    float graphSideContentH;
    float graphSideViewTop;
    float graphSideViewBottom;
    float graphSideX;
    float graphSideW;

    DynamicArray<ClickRect> graphFilterTeamRects;
    DynamicArray<MyString> graphFilterTeamLabels;
    ClickRect graphWeightRects[4];
    double graphWeightValues[4];

    DynamicArray<ClickRect> graphNodeRects;
    DynamicArray<int> graphNodeIds;
    DynamicArray<ClickRect> graphConnRects;
    DynamicArray<int> graphConnIds;
    DynamicArray<ClickRect> graphRecRects;
    DynamicArray<int> graphRecIds;

    // Graph deterministic 2D layout cache
    DynamicArray<float> layoutNodeX;
    DynamicArray<float> layoutNodeY;
    DynamicArray<MyString> layoutTeamNames;
    DynamicArray<float> layoutTeamCenterX;
    DynamicArray<float> layoutTeamCenterY;
    bool graphLayoutBuilt;

    static void enableWindowsDpiAwareness();
    ThemePalette getPalette() const;
    void rebuildDotGrid();
    void populateTeamOptions();
    void ensureGraphLayout();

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
    void triggerSearch(const MyString& query, const MyString& teamMode);
    void jumpToGraphForTurn(const ConversationTurn& turn);

    void handleMouseClick(float mx, float my, bool isRightClick = false);
    void handleMouseScroll(float mx, float my, float delta);
    void handleEvents();
    void renderFrame();

    void drawTopNavBar(const ThemePalette& p, float mx, float my);
    void drawSearchTab(const ThemePalette& p, float mx, float my);
    void drawComposerBar(const ThemePalette& p, float mx, float my,
                         float colX, float colW, float compY, float compH);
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
