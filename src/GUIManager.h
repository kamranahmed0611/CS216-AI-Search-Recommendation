#ifndef GUI_MANAGER_H
#define GUI_MANAGER_H

#include <SFML/Graphics.hpp>
#include "../modules/MyString.h"
#include "../modules/DynamicArray.h"
#include "AppController.h"

// ============================================================================
// GUIManager.h - Warm Light Editorial SFML 3.0.2 GUI (Zero-STL)
// Tab 0 (Search): Hero landing + Synthesized Answer Feed + Document Reader
//                 + Overlay Drawers (AVL Library A-Z & Search History).
// Tab 1 (Graph):  Concentric 2-ring BFS Concept Graph + Dijkstra Shortest Path.
// ============================================================================

struct ClickRect {
    float x, y, w, h;
    ClickRect() : x(0.0f), y(0.0f), w(0.0f), h(0.0f) {}
    ClickRect(float px, float py, float pw, float ph) : x(px), y(py), w(pw), h(ph) {}
    bool contains(float mx, float my) const {
        return w > 0.0f && h > 0.0f && mx >= x && mx <= (x + w) && my >= y && my <= (y + h);
    }
};

class GUIManager {
private:
    unsigned int winW, winH;
    sf::RenderWindow window;
    sf::Font uiFont, monoFont;
    bool fontLoaded, monoLoaded;

    AppController& app;
    int activeTab;       // 0 = Search, 1 = Graph
    int drawerMode;      // 0 = None, 1 = Library (AVL), 2 = History
    bool forceHeroView;
    bool readerExplicitlyOpened;
    bool traceExpanded;

    MyString inputBuffer;
    DynamicArray<MyString> categoryOptions;
    int categoryIdx;
    bool inputFocused;
    DynamicArray<MyString> suggestions;
    MyString autocompleteWord;

    float feedScrollY, feedContentH;
    float readerScrollY, readerContentH;
    float drawerScrollY, drawerContentH;
    float graphListScrollY, graphListContentH;
    float caretTimer, toastTimer;
    MyString toastMessage;
    int lastReaderDocIdx, lastReaderHighlightId;

    ClickRect feedViewRect, readerViewRect, drawerViewRect, drawerPanelRect, graphListViewRect;
    ClickRect logoRect, tabRects[2], libraryBtnRect, historyBtnRect, reloadBtnRect;
    ClickRect inputRect, searchBtnRect, backBtnRect, catBtnRect;
    ClickRect traceToggleRect, voiceBtnRect, exploreGraphBtnRect, drawerCloseRect;
    ClickRect graphReadBtnRect, graphAskBtnRect;

    DynamicArray<ClickRect> suggRects, heroCatRects, presetRects;
    DynamicArray<ClickRect> sourceCardRects, relatedChipRects;
    DynamicArray<MyString> relatedChipQueries;
    DynamicArray<ClickRect> drawerItemRects;
    DynamicArray<int> drawerDocIds;
    DynamicArray<ClickRect> graphNodeRects, graphRecRects, dijkstraStepRects;
    DynamicArray<int> graphNodeIds, graphRecIds, dijkstraStepIds;

    static void enableDpiAwareness();
    static sf::Color categoryColor(const MyString& cat);
    static sf::Color categoryBgColor(const MyString& cat);

    void populateCategoryOptions();
    void syncCategoryIdxFromApp();
    bool isHeroMode() const;
    MyString fitTextToWidth(const MyString& text, unsigned int size, float maxW,
                            bool mono = false, bool bold = false) const;
    void drawDotGrid(float x, float y, float w, float h);
    void drawRoundedRect(float x, float y, float w, float h, float r,
                         sf::Color fill, sf::Color outline, float thick = 1.0f);
    void drawElevatedCard(float x, float y, float w, float h, float r,
                          sf::Color fill, sf::Color outline, float thick = 1.0f);
    void drawThickLine(float x1, float y1, float x2, float y2, float thick, sf::Color col);
    void drawText(const MyString& str, float x, float y, unsigned int size,
                  sf::Color color, bool mono = false, bool bold = false);
    float measureText(const MyString& str, unsigned int size,
                      bool mono = false, bool bold = false) const;
    float drawPill(const MyString& label, float x, float y, float h,
                   sf::Color bg, sf::Color outline, sf::Color fg,
                   unsigned int fontSize = 12, float padX = 11.0f, bool bold = false);
    MyString wrapText(const MyString& text, unsigned int size, float maxW,
                      int maxLines = 0, bool bold = false) const;

    void applySuggestion(int idx);
    void runSearch(const MyString& query, const MyString& catMode);
    void handleClick(float mx, float my, bool rightClick);
    void handleEvents();
    void renderFrame();

    void drawTopBar(float mx, float my);
    void drawToast();
    void drawHeroView(float mx, float my);
    void drawAnswerView(float mx, float my);
    void drawDocumentReader(float x, float y, float w, float h, float mx, float my);
    void drawOverlayDrawer(float mx, float my);
    void drawGraphTab(float mx, float my);

public:
    explicit GUIManager(AppController& controller);

    bool initWindow(bool fixedScreenshotSize = false);
    void run();
    bool captureScreenshot(const MyString& outputPath);
    void setActiveTab(int tabIdx);
};

#endif // GUI_MANAGER_H
