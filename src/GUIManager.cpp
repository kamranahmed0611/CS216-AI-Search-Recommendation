// GUIManager.cpp - SFML 3.0.2 desktop interface (Warm Light Editorial theme).
// Renders Search (Hero + Answer Feed + Document Reader), Concept Graph (BFS + Dijkstra),
// AVL Library drawer, and Query History drawer, with --screenshot verification mode.

#include "GUIManager.h"
#include <cmath>
#include <cstddef>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace {

// Warm Alabaster Light Editorial Palette (Light Mode Only)
const sf::Color COL_BG(246, 244, 239);          // #F6F4EF
const sf::Color COL_DOT(221, 216, 204);         // #DDD8CC
const sf::Color COL_WHITE(255, 255, 255);       // #FFFFFF
const sf::Color COL_ALT(241, 239, 233);         // #F1EFE9
const sf::Color COL_BORDER(223, 219, 210);      // #DFDBD2
const sf::Color COL_INK(24, 27, 34);            // #181B22
const sf::Color COL_MUTED(100, 108, 122);       // #646C7A
const sf::Color COL_CORAL(224, 79, 51);         // #E04F33
const sf::Color COL_CORAL_BG(254, 241, 237);    // #FEF1ED
const sf::Color COL_COBALT(37, 99, 235);        // #2563EB
const sf::Color COL_COBALT_BG(239, 245, 255);   // #EFF5FF
const sf::Color COL_EMERALD(22, 138, 86);       // #168A56
const sf::Color COL_EMERALD_BG(236, 250, 243);  // #ECFAF3
const sf::Color COL_AMBER(186, 117, 14);        // #BA750E
const sf::Color COL_AMBER_BG(254, 248, 232);    // #FEF8E8
const sf::Color COL_PLUM(124, 58, 237);         // #7C3AED
const sf::Color COL_PLUM_BG(245, 240, 255);     // #F5F0FF
const sf::Color COL_SHADOW_1(24, 27, 34, 8);
const sf::Color COL_SHADOW_2(24, 27, 34, 15);
const sf::Color COL_RING(230, 226, 217);
const sf::Color COL_EDGE(206, 201, 191);

float snapPx(float v) { return std::floor(v + 0.5f); }
float clampF(float v, float lo, float hi) { return (v < lo) ? lo : ((v > hi) ? hi : v); }
float minF(float a, float b) { return (a < b) ? a : b; }
float maxF(float a, float b) { return (a > b) ? a : b; }

MyString fmtInt(int v) { char b[32]; myIntToStr(v, b, 32); return MyString(b); }
MyString fmtDouble(double v, int dec) { char b[48]; myDoubleToStr(v, dec, b, 48); return MyString(b); }

MyString truncateStr(const MyString& s, int maxLen) {
    if (s.length() <= maxLen || maxLen < 4) return s;
    return s.substr(0, maxLen - 3) + MyString("...");
}

void splitLines(const MyString& s, DynamicArray<MyString>& out) {
    out.clear();
    int start = 0;
    for (int i = 0; i <= s.length(); ++i) {
        if (i == s.length() || s[i] == '\n') {
            out.pushBack(s.substr(start, i - start));
            start = i + 1;
        }
    }
    if (out.isEmpty()) out.pushBack(MyString(""));
}

sf::View pushViewport(sf::RenderWindow& win, unsigned int winW, unsigned int winH,
                      float x, float y, float w, float h) {
    sf::View prev = win.getView();
    sf::View v(sf::FloatRect({x, y}, {maxF(1.0f, w), maxF(1.0f, h)}));
    v.setViewport(sf::FloatRect(
        {x / static_cast<float>(winW), y / static_cast<float>(winH)},
        {maxF(1.0f, w) / static_cast<float>(winW), maxF(1.0f, h) / static_cast<float>(winH)}
    ));
    win.setView(v);
    return prev;
}

bool containsInt(const DynamicArray<int>& arr, int val) {
    for (int i = 0; i < arr.size(); ++i) if (arr[i] == val) return true;
    return false;
}

bool isDijkstraEdge(const DynamicArray<int>& trail, int u, int v) {
    for (int i = 0; i + 1 < trail.size(); ++i) {
        if ((trail[i] == u && trail[i + 1] == v) || (trail[i] == v && trail[i + 1] == u)) return true;
    }
    return false;
}

} // namespace

// ============================================================================
// Setup, Palette Helpers & Drawing Primitives
// ============================================================================

void GUIManager::enableDpiAwareness() {
    HMODULE user32 = LoadLibraryA("user32.dll");
    if (user32) {
        typedef BOOL(WINAPI* SetDpiFn)(void*);
        SetDpiFn fn = reinterpret_cast<SetDpiFn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "SetProcessDpiAwarenessContext")));
        if (fn && fn(reinterpret_cast<void*>(static_cast<long long>(-4)))) {
            FreeLibrary(user32);
            return;
        }
        FreeLibrary(user32);
    }
    SetProcessDPIAware();
}

sf::Color GUIManager::categoryColor(const MyString& cat) {
    if (cat.containsIgnoreCase("ai") || cat.containsIgnoreCase("nlp")) return COL_COBALT;
    if (cat.containsIgnoreCase("dsa")) return COL_EMERALD;
    if (cat.containsIgnoreCase("data") || cat.containsIgnoreCase("ir")) return COL_AMBER;
    if (cat.containsIgnoreCase("sys")) return COL_PLUM;
    return COL_CORAL;
}

sf::Color GUIManager::categoryBgColor(const MyString& cat) {
    if (cat.containsIgnoreCase("ai") || cat.containsIgnoreCase("nlp")) return COL_COBALT_BG;
    if (cat.containsIgnoreCase("dsa")) return COL_EMERALD_BG;
    if (cat.containsIgnoreCase("data") || cat.containsIgnoreCase("ir")) return COL_AMBER_BG;
    if (cat.containsIgnoreCase("sys")) return COL_PLUM_BG;
    return COL_CORAL_BG;
}

GUIManager::GUIManager(AppController& controller)
    : winW(1440), winH(900), fontLoaded(false), monoLoaded(false),
      app(controller), activeTab(0), drawerMode(0), forceHeroView(false),
      readerExplicitlyOpened(false), traceExpanded(false),
      inputBuffer(""), categoryOptions(8), categoryIdx(0), inputFocused(true),
      suggestions(8), autocompleteWord(""),
      feedScrollY(0.0f), feedContentH(0.0f),
      readerScrollY(0.0f), readerContentH(0.0f),
      drawerScrollY(0.0f), drawerContentH(0.0f),
      graphListScrollY(0.0f), graphListContentH(0.0f),
      caretTimer(0.0f), toastTimer(0.0f), toastMessage(""),
      lastReaderDocIdx(-1), lastReaderHighlightId(-1),
      suggRects(8), heroCatRects(8), presetRects(8),
      sourceCardRects(8), relatedChipRects(8), relatedChipQueries(8),
      drawerItemRects(40), drawerDocIds(40),
      graphNodeRects(24), graphRecRects(16), dijkstraStepRects(12),
      graphNodeIds(24), graphRecIds(16), dijkstraStepIds(12) {
    populateCategoryOptions();
}

void GUIManager::populateCategoryOptions() {
    categoryOptions.clear();
    categoryOptions.pushBack(MyString("All"));
    const DynamicArray<MyString>& cats = app.getCategories();
    for (int i = 0; i < cats.size(); ++i) {
        if (!categoryOptions.contains(cats[i])) categoryOptions.pushBack(cats[i]);
    }
    if (categoryIdx >= categoryOptions.size()) categoryIdx = 0;
}

void GUIManager::syncCategoryIdxFromApp() {
    const MyString& active = app.getActiveCategory();
    if (active.isEmpty() || active.equalsIgnoreCase("ALL") || active.equalsIgnoreCase("All")) {
        categoryIdx = 0;
        return;
    }
    for (int i = 0; i < categoryOptions.size(); ++i) {
        if (categoryOptions[i].equalsIgnoreCase(active)) {
            categoryIdx = i;
            return;
        }
    }
    categoryIdx = 0;
}

bool GUIManager::isHeroMode() const {
    return forceHeroView || (app.getCurrentQuery().isEmpty() && !readerExplicitlyOpened);
}

MyString GUIManager::fitTextToWidth(const MyString& text, unsigned int size, float maxW,
                                    bool mono, bool bold) const {
    if (text.isEmpty() || maxW <= 20.0f) return text;
    if (measureText(text, size, mono, bold) <= maxW) return text;
    int lo = 1;
    int hi = text.length();
    int best = 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        MyString cand = text.substr(0, mid) + MyString("...");
        if (measureText(cand, size, mono, bold) <= maxW) {
            best = mid;
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return text.substr(0, best) + MyString("...");
}

bool GUIManager::initWindow(bool fixedScreenshotSize) {
    enableDpiAwareness();
    fontLoaded = uiFont.openFromFile("C:/Windows/Fonts/segoeui.ttf");
    if (!fontLoaded) fontLoaded = uiFont.openFromFile("C:/Windows/Fonts/arial.ttf");
    monoLoaded = monoFont.openFromFile("C:/Windows/Fonts/consola.ttf");
    if (!monoLoaded) { monoFont = uiFont; monoLoaded = fontLoaded; }
    if (!fontLoaded) return false;

    if (fixedScreenshotSize) {
        winW = 1440;
        winH = 900;
    } else {
        sf::Vector2u desk = sf::VideoMode::getDesktopMode().size;
        winW = (desk.x > 1500u) ? 1440u : (desk.x > 1100u ? 1280u : 1024u);
        winH = (desk.y > 960u)  ? 900u  : (desk.y > 840u  ? 820u  : 720u);
    }

    sf::ContextSettings ctx;
    ctx.antiAliasingLevel = 8;
    window.create(sf::VideoMode({winW, winH}), "Perplexity C++ | CS-216 Knowledge Engine",
                  sf::Style::Default, sf::State::Windowed, ctx);
    window.setFramerateLimit(60);
    window.setKeyRepeatEnabled(true);
    window.setView(sf::View(sf::FloatRect({0.0f, 0.0f}, {static_cast<float>(winW), static_cast<float>(winH)})));
    return true;
}

void GUIManager::drawDotGrid(float x, float y, float w, float h) {
    const float step = 24.0f;
    sf::VertexArray dots(sf::PrimitiveType::Triangles);
    for (float py = snapPx(y + 12.0f); py < y + h - 4.0f; py += step) {
        for (float px = snapPx(x + 12.0f); px < x + w - 4.0f; px += step) {
            sf::Vertex v0{{px, py}, COL_DOT};
            sf::Vertex v1{{px + 2.0f, py}, COL_DOT};
            sf::Vertex v2{{px + 2.0f, py + 2.0f}, COL_DOT};
            sf::Vertex v3{{px, py + 2.0f}, COL_DOT};
            dots.append(v0); dots.append(v1); dots.append(v2);
            dots.append(v0); dots.append(v2); dots.append(v3);
        }
    }
    window.draw(dots);
}

void GUIManager::drawRoundedRect(float x, float y, float w, float h, float r,
                                 sf::Color fill, sf::Color outline, float thick) {
    if (w <= 0.0f || h <= 0.0f) return;
    float rad = clampF(r, 1.0f, minF(w * 0.5f, h * 0.5f));
    const int segs = 6;
    const double PI = 3.14159265358979323846;
    sf::ConvexShape shape(static_cast<std::size_t>(segs * 4));
    float sx = snapPx(x), sy = snapPx(y), sw = snapPx(w), sh = snapPx(h);
    float cx[4] = { sx + sw - rad, sx + sw - rad, sx + rad, sx + rad };
    float cy[4] = { sy + rad, sy + sh - rad, sy + sh - rad, sy + rad };
    double ang0[4] = { -PI * 0.5, 0.0, PI * 0.5, PI };
    int idx = 0;
    for (int c = 0; c < 4; ++c) {
        for (int k = 0; k < segs; ++k) {
            double a = ang0[c] + (PI * 0.5) * static_cast<double>(k) / static_cast<double>(segs - 1);
            shape.setPoint(static_cast<std::size_t>(idx++), {
                cx[c] + rad * static_cast<float>(std::cos(a)),
                cy[c] + rad * static_cast<float>(std::sin(a))
            });
        }
    }
    shape.setFillColor(fill);
    shape.setOutlineColor(outline);
    shape.setOutlineThickness(thick);
    window.draw(shape);
}

void GUIManager::drawElevatedCard(float x, float y, float w, float h, float r,
                                  sf::Color fill, sf::Color outline, float thick) {
    drawRoundedRect(x, y + 4.0f, w, h, r + 1.0f, COL_SHADOW_1, sf::Color::Transparent, 0.0f);
    drawRoundedRect(x, y + 2.0f, w, h, r, COL_SHADOW_2, sf::Color::Transparent, 0.0f);
    drawRoundedRect(x, y, w, h, r, fill, outline, thick);
}

void GUIManager::drawThickLine(float x1, float y1, float x2, float y2, float thick, sf::Color col) {
    float dx = x2 - x1, dy = y2 - y1;
    float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.5f) return;
    sf::RectangleShape bar({len, thick});
    bar.setOrigin({0.0f, thick * 0.5f});
    bar.setPosition({x1, y1});
    bar.setRotation(sf::radians(std::atan2(dy, dx)));
    bar.setFillColor(col);
    window.draw(bar);
}

void GUIManager::drawText(const MyString& str, float x, float y, unsigned int size,
                          sf::Color color, bool mono, bool bold) {
    if (!fontLoaded || str.isEmpty()) return;
    const sf::Font& f = (mono && monoLoaded) ? monoFont : uiFont;
    sf::Text txt(f, sf::String(str.c_str()), size);
    if (bold) txt.setStyle(sf::Text::Bold);
    txt.setPosition({snapPx(x), snapPx(y)});
    txt.setFillColor(color);
    window.draw(txt);
}

float GUIManager::measureText(const MyString& str, unsigned int size, bool mono, bool bold) const {
    if (!fontLoaded || str.isEmpty()) return 0.0f;
    const sf::Font& f = (mono && monoLoaded) ? monoFont : uiFont;
    sf::Text txt(f, sf::String(str.c_str()), size);
    if (bold) txt.setStyle(sf::Text::Bold);
    return txt.getLocalBounds().size.x;
}

float GUIManager::drawPill(const MyString& label, float x, float y, float h,
                           sf::Color bg, sf::Color outline, sf::Color fg,
                           unsigned int fontSize, float padX, bool bold) {
    float w = measureText(label, fontSize, false, bold) + padX * 2.0f;
    drawRoundedRect(x, y, w, h, h * 0.5f, bg, outline, 1.0f);
    drawText(label, x + padX, y + (h - static_cast<float>(fontSize) * 1.28f) * 0.5f, fontSize, fg, false, bold);
    return w;
}

MyString GUIManager::wrapText(const MyString& text, unsigned int size, float maxW, int maxLines, bool bold) const {
    if (text.isEmpty() || maxW < 40.0f) return text;
    MyString out, line, word;
    int lineCount = 1;
    bool truncated = false;

    auto flushWord = [&]() {
        if (word.isEmpty() || truncated) return;
        MyString cand = line.isEmpty() ? word : (line + MyString(" ") + word);
        if (measureText(cand, size, false, bold) <= maxW) {
            line = cand;
        } else if (!line.isEmpty()) {
            if (maxLines > 0 && lineCount >= maxLines) {
                int cut = line.length() > 4 ? line.length() - 3 : line.length();
                out = out + line.substr(0, cut) + MyString("...");
                line.clear();
                truncated = true;
            } else {
                out = out + line + MyString("\n");
                ++lineCount;
                line = word;
            }
        } else {
            line = word;
        }
        word.clear();
    };

    for (int i = 0; i < text.length() && !truncated; ++i) {
        char c = text[i];
        if (c == '\r') continue;
        if (c == '\n') {
            flushWord();
            if (truncated) break;
            if (maxLines > 0 && lineCount >= maxLines) {
                out = out + line;
                line.clear();
                truncated = true;
                break;
            }
            out = out + line + MyString("\n");
            ++lineCount;
            line.clear();
        } else if (c == ' ' || c == '\t') {
            flushWord();
        } else {
            word.pushBack(c);
        }
    }
    flushWord();
    if (!truncated && !line.isEmpty()) out = out + line;
    return out;
}

void GUIManager::applySuggestion(int idx) {
    if (idx < 0 || idx >= suggestions.size()) return;
    int cut = inputBuffer.length();
    while (cut > 0 && myIsAlphaNum(inputBuffer[cut - 1])) --cut;
    inputBuffer = inputBuffer.substr(0, cut) + suggestions[idx] + MyString(" ");
    suggestions.clear();
}

void GUIManager::runSearch(const MyString& query, const MyString& catMode) {
    MyString trimmed = query.trim();
    if (trimmed.isEmpty()) return;
    MyString mode = (catMode.isEmpty() || catMode.equalsIgnoreCase("All")) ? MyString("ALL") : catMode;
    for (int i = 0; i < categoryOptions.size(); ++i) {
        if (categoryOptions[i].equalsIgnoreCase(catMode)) { categoryIdx = i; break; }
    }
    if (mode.equalsIgnoreCase("ALL")) categoryIdx = 0;

    inputBuffer = trimmed;
    suggestions.clear();
    forceHeroView = false;
    readerExplicitlyOpened = false;
    drawerMode = 0;
    activeTab = 0;
    feedScrollY = 0.0f;
    readerScrollY = 0.0f;
    app.executeSearch(trimmed, mode, true);
}

// ============================================================================
// Top Navigation Bar & Toast
// ============================================================================

void GUIManager::drawTopBar(float mx, float my) {
    float wf = static_cast<float>(winW);
    sf::RectangleShape shadow({wf, 3.0f});
    shadow.setPosition({0.0f, 56.0f});
    shadow.setFillColor(COL_SHADOW_1);
    window.draw(shadow);

    sf::RectangleShape bg({wf, 56.0f});
    bg.setFillColor(COL_WHITE);
    window.draw(bg);

    sf::RectangleShape sep({wf, 1.0f});
    sep.setPosition({0.0f, 55.0f});
    sep.setFillColor(COL_BORDER);
    window.draw(sep);

    // Left: Vector Node Logo + Brand Title (click returns to Hero view)
    logoRect = ClickRect(20.0f, 10.0f, 194.0f, 36.0f);
    bool logoHover = logoRect.contains(mx, my);
    drawRoundedRect(24.0f, 14.0f, 28.0f, 28.0f, 8.0f,
                    logoHover ? sf::Color(206, 66, 39) : COL_CORAL, COL_CORAL, 0.0f);
    drawThickLine(32.0f, 24.0f, 44.0f, 21.0f, 1.6f, COL_WHITE);
    drawThickLine(32.0f, 24.0f, 41.0f, 34.0f, 1.6f, COL_WHITE);
    drawThickLine(44.0f, 21.0f, 41.0f, 34.0f, 1.4f, sf::Color(255, 255, 255, 190));
    float nx[3] = {32.0f, 44.0f, 41.0f};
    float ny[3] = {24.0f, 21.0f, 34.0f};
    for (int i = 0; i < 3; ++i) {
        sf::CircleShape node(2.8f);
        node.setOrigin({2.8f, 2.8f});
        node.setPosition({nx[i], ny[i]});
        node.setFillColor(COL_WHITE);
        window.draw(node);
    }
    drawText(MyString("PERPLEXITY C++"), 60.0f, 17.0f, 16, COL_INK, false, true);

    const CorpusStats& st = app.getStats();
    MyString corpusPill = fmtInt(st.totalDocs) + MyString(" Docs  |  ")
                        + fmtInt(app.getCategories().size()) + MyString(" Categories");
    drawPill(corpusPill, 220.0f, 15.0f, 26.0f, COL_ALT, COL_BORDER, COL_MUTED, 11, 10.0f, false);

    // Center: 2 Clean Tabs (Search | Graph)
    float segW = 192.0f;
    float segX = snapPx((wf - segW) * 0.5f);
    drawRoundedRect(segX, 10.0f, segW, 36.0f, 18.0f, COL_ALT, COL_BORDER, 1.0f);
    const char* tabLabels[2] = { "Search", "Graph" };
    for (int t = 0; t < 2; ++t) {
        float tx = segX + 3.0f + static_cast<float>(t) * 93.0f;
        tabRects[t] = ClickRect(tx, 13.0f, 93.0f, 30.0f);
        bool active = (activeTab == t);
        bool hov = tabRects[t].contains(mx, my);
        if (active) {
            drawRoundedRect(tx, 13.0f, 93.0f, 30.0f, 15.0f, COL_WHITE, COL_BORDER, 1.0f);
        } else if (hov) {
            drawRoundedRect(tx, 13.0f, 93.0f, 30.0f, 15.0f, sf::Color(255, 255, 255, 130), sf::Color::Transparent, 0.0f);
        }
        MyString lbl(tabLabels[t]);
        float tw = measureText(lbl, 13, false, active);
        drawText(lbl, tx + (93.0f - tw) * 0.5f, 19.0f, 13, active ? COL_CORAL : COL_MUTED, false, active);
    }

    // Right: Library (AVL), History, Reload Docs
    float rx = wf - 24.0f;
    MyString reloadLbl("Reload Docs");
    float reloadW = measureText(reloadLbl, 12, false, true) + 24.0f;
    rx -= reloadW;
    reloadBtnRect = ClickRect(rx, 12.0f, reloadW, 32.0f);
    bool reloadHov = reloadBtnRect.contains(mx, my);
    drawRoundedRect(rx, 12.0f, reloadW, 32.0f, 9.0f,
                    reloadHov ? COL_CORAL_BG : COL_WHITE,
                    reloadHov ? COL_CORAL : COL_BORDER, 1.0f);
    drawText(reloadLbl, rx + 12.0f, 20.0f, 12, reloadHov ? COL_CORAL : COL_INK, false, true);

    rx -= 8.0f;
    int histCount = app.getQueryHistory().size();
    MyString histLbl = (histCount > 0)
        ? (MyString("History (") + fmtInt(histCount) + MyString(")"))
        : MyString("History");
    float histW = measureText(histLbl, 12, false, drawerMode == 2) + 24.0f;
    rx -= histW;
    historyBtnRect = ClickRect(rx, 12.0f, histW, 32.0f);
    bool histActive = (drawerMode == 2);
    bool histHov = historyBtnRect.contains(mx, my);
    drawRoundedRect(rx, 12.0f, histW, 32.0f, 9.0f,
                    histActive ? COL_COBALT_BG : (histHov ? COL_ALT : COL_WHITE),
                    histActive ? COL_COBALT : COL_BORDER, 1.0f);
    drawText(histLbl, rx + 12.0f, 20.0f, 12, histActive ? COL_COBALT : COL_INK, false, histActive);

    rx -= 8.0f;
    MyString libLbl("Library (AVL)");
    float libW = measureText(libLbl, 12, false, drawerMode == 1) + 24.0f;
    rx -= libW;
    libraryBtnRect = ClickRect(rx, 12.0f, libW, 32.0f);
    bool libActive = (drawerMode == 1);
    bool libHov = libraryBtnRect.contains(mx, my);
    drawRoundedRect(rx, 12.0f, libW, 32.0f, 9.0f,
                    libActive ? COL_EMERALD_BG : (libHov ? COL_ALT : COL_WHITE),
                    libActive ? COL_EMERALD : COL_BORDER, 1.0f);
    drawText(libLbl, rx + 12.0f, 20.0f, 12, libActive ? COL_EMERALD : COL_INK, false, libActive);
}

void GUIManager::drawToast() {
    if (toastTimer <= 0.0f || toastMessage.isEmpty()) return;
    float tw = measureText(toastMessage, 12, false, true) + 34.0f;
    float tx = static_cast<float>(winW) - tw - 24.0f;
    float ty = 66.0f;
    drawElevatedCard(tx, ty, tw, 34.0f, 10.0f, COL_EMERALD_BG, COL_EMERALD, 1.2f);
    sf::CircleShape dot(4.0f);
    dot.setOrigin({4.0f, 4.0f});
    dot.setPosition({tx + 14.0f, ty + 17.0f});
    dot.setFillColor(COL_EMERALD);
    window.draw(dot);
    drawText(toastMessage, tx + 24.0f, ty + 9.0f, 12, COL_EMERALD, false, true);
}

// ============================================================================
// Tab 0 — Hero State (Perplexity Landing)
// ============================================================================

void GUIManager::drawHeroView(float mx, float my) {
    float wf = static_cast<float>(winW);
    float hf = static_cast<float>(winH);
    bool compactH = (hf < 740.0f);
    float heroW = minF(780.0f, wf - 80.0f);
    float hx = snapPx((wf - heroW) * 0.5f);
    float cy = compactH ? maxF(68.0f, (hf - 56.0f) * 0.05f + 54.0f)
                        : maxF(86.0f, (hf - 56.0f) * 0.13f + 40.0f);

    suggRects.clear();
    heroCatRects.clear();
    presetRects.clear();
    backBtnRect = ClickRect();
    catBtnRect = ClickRect();
    traceToggleRect = ClickRect();
    voiceBtnRect = ClickRect();
    exploreGraphBtnRect = ClickRect();
    sourceCardRects.clear();
    relatedChipRects.clear();

    // Eyebrow pill
    MyString eyebrow("PURE C++17 ZERO-STL KNOWLEDGE ENGINE");
    float ew = measureText(eyebrow, 11, false, true) + 24.0f;
    drawPill(eyebrow, (wf - ew) * 0.5f, cy, 24.0f, COL_CORAL_BG, sf::Color(242, 188, 176), COL_CORAL, 11, 12.0f, true);
    cy += 38.0f;

    // Editorial Headline & Subtitle
    MyString headline("Ask anything across your CS & AI Knowledge Base");
    float hw = measureText(headline, 28, false, true);
    drawText(headline, (wf - hw) * 0.5f, cy, 28, COL_INK, false, true);
    cy += 42.0f;

    MyString sub("Grounded offline synthesis with sentence-level citations, AVL catalog, and semantic concept graph.");
    float sw = measureText(sub, 14, false, false);
    drawText(sub, (wf - sw) * 0.5f, cy, 14, COL_MUTED, false, false);
    cy += 38.0f;

    // Prominent Elevated Search Bar
    inputRect = ClickRect(hx, cy, heroW, 56.0f);
    drawElevatedCard(hx, cy, heroW, 56.0f, 16.0f, COL_WHITE,
                     inputFocused ? COL_CORAL : COL_BORDER, inputFocused ? 1.6f : 1.0f);

    // Magnifying glass vector icon
    sf::CircleShape lens(7.0f);
    lens.setPosition({hx + 20.0f, cy + 19.0f});
    lens.setFillColor(sf::Color::Transparent);
    lens.setOutlineColor(COL_MUTED);
    lens.setOutlineThickness(1.8f);
    window.draw(lens);
    drawThickLine(hx + 32.0f, cy + 31.0f, hx + 37.0f, cy + 36.0f, 1.8f, COL_MUTED);

    // Search CTA inside bar
    float btnW = 92.0f;
    searchBtnRect = ClickRect(hx + heroW - btnW - 8.0f, cy + 8.0f, btnW, 40.0f);
    bool askHov = searchBtnRect.contains(mx, my);
    drawRoundedRect(searchBtnRect.x, searchBtnRect.y, btnW, 40.0f, 11.0f,
                    askHov ? sf::Color(206, 66, 39) : COL_CORAL, COL_CORAL, 0.0f);
    MyString askLbl("Ask ->");
    float aw = measureText(askLbl, 14, false, true);
    drawText(askLbl, searchBtnRect.x + (btnW - aw) * 0.5f, searchBtnRect.y + 11.0f, 14, COL_WHITE, false, true);

    // Editable input text + caret
    float textMaxW = heroW - btnW - 70.0f;
    if (inputBuffer.isEmpty()) {
        drawText(MyString("Ask about Transformers, BM25, AVL rotations, Dijkstra, TCP..."),
                 hx + 48.0f, cy + 18.0f, 15, sf::Color(152, 158, 170));
        if (inputFocused && std::fmod(caretTimer, 1.0f) < 0.55f) {
            sf::RectangleShape caret({1.8f, 22.0f});
            caret.setPosition({snapPx(hx + 47.0f), cy + 17.0f});
            caret.setFillColor(COL_CORAL);
            window.draw(caret);
        }
    } else {
        MyString shown = inputBuffer;
        while (shown.length() > 4 && measureText(shown, 15) > textMaxW) {
            shown = shown.substr(1, shown.length() - 1);
        }
        drawText(shown, hx + 48.0f, cy + 18.0f, 15, COL_INK);
        if (inputFocused && std::fmod(caretTimer, 1.0f) < 0.55f) {
            float cxCaret = hx + 49.0f + measureText(shown, 15);
            sf::RectangleShape caret({1.8f, 22.0f});
            caret.setPosition({snapPx(cxCaret), cy + 17.0f});
            caret.setFillColor(COL_CORAL);
            window.draw(caret);
        }
    }
    cy += compactH ? 62.0f : 68.0f;

    // Inline Trie Autocomplete Chips (when typing)
    if (!suggestions.isEmpty()) {
        float sx = hx + 6.0f;
        drawText(MyString("Trie:"), sx, cy + 5.0f, 12, COL_MUTED, true, true);
        sx += 44.0f;
        for (int i = 0; i < suggestions.size() && i < 6; ++i) {
            float pw = measureText(suggestions[i], 12, false, false) + 22.0f;
            if (sx + pw > hx + heroW) break;
            ClickRect r(sx, cy, pw, 26.0f);
            suggRects.pushBack(r);
            bool hov = r.contains(mx, my);
            drawPill(suggestions[i], sx, cy, 26.0f,
                     hov ? COL_CORAL_BG : COL_WHITE,
                     hov ? COL_CORAL : COL_BORDER,
                     hov ? COL_CORAL : COL_INK, 12, 11.0f, false);
            sx += pw + 8.0f;
        }
        cy += compactH ? 32.0f : 38.0f;
    }

    // Category Filter Pills (centered)
    float totalCatW = 0.0f;
    for (int i = 0; i < categoryOptions.size(); ++i) {
        totalCatW += measureText(categoryOptions[i], 12, false, i == categoryIdx) + 28.0f;
        if (i + 1 < categoryOptions.size()) totalCatW += 8.0f;
    }
    float catX = snapPx((wf - totalCatW) * 0.5f);
    for (int i = 0; i < categoryOptions.size(); ++i) {
        bool active = (i == categoryIdx);
        float pw = measureText(categoryOptions[i], 12, false, active) + 28.0f;
        ClickRect r(catX, cy, pw, 30.0f);
        heroCatRects.pushBack(r);
        bool hov = r.contains(mx, my);
        sf::Color accent = (i == 0) ? COL_INK : categoryColor(categoryOptions[i]);
        sf::Color bg = active ? accent : (hov ? COL_ALT : COL_WHITE);
        sf::Color border = active ? accent : (hov ? accent : COL_BORDER);
        sf::Color fg = active ? COL_WHITE : COL_INK;
        drawPill(categoryOptions[i], catX, cy, 30.0f, bg, border, fg, 12, 14.0f, active);
        catX += pw + 8.0f;
    }
    cy += compactH ? 42.0f : 54.0f;

    // Starter Questions 2x2 Grid
    drawText(MyString("STARTER QUESTIONS"), hx + 2.0f, cy, 11, COL_MUTED, false, true);
    cy += 20.0f;

    const DynamicArray<PresetQuery>& presets = app.getPresets();
    int gridCount = presets.size() < 4 ? presets.size() : 4;
    float gap = compactH ? 10.0f : 14.0f;
    float cardW = (heroW - gap) * 0.5f;
    float cardH = compactH ? 88.0f : 98.0f;
    float cardsBottom = cy;
    for (int i = 0; i < gridCount; ++i) {
        int row = i / 2;
        int col = i % 2;
        float px = hx + static_cast<float>(col) * (cardW + gap);
        float py = cy + static_cast<float>(row) * (cardH + gap);
        if (py + cardH > cardsBottom) cardsBottom = py + cardH;
        ClickRect r(px, py, cardW, cardH);
        presetRects.pushBack(r);
        bool hov = r.contains(mx, my);
        drawElevatedCard(px, py, cardW, cardH, 12.0f, COL_WHITE,
                         hov ? COL_CORAL : COL_BORDER, hov ? 1.5f : 1.0f);

        sf::Color cCol = categoryColor(presets[i].category);
        sf::Color cBg = categoryBgColor(presets[i].category);
        drawPill(presets[i].category, px + 14.0f, py + 12.0f, 22.0f, cBg, cBg, cCol, 11, 9.0f, true);
        drawText(MyString("->"), px + cardW - 28.0f, py + 13.0f, 13, hov ? COL_CORAL : COL_MUTED, false, true);

        MyString wrapped = wrapText(presets[i].query, 13, cardW - 28.0f, 2);
        DynamicArray<MyString> lines(4);
        splitLines(wrapped, lines);
        for (int li = 0; li < lines.size(); ++li) {
            drawText(lines[li], px + 14.0f, py + 42.0f + static_cast<float>(li) * 19.0f, 13, COL_INK, false, false);
        }
    }

    // Subtle Editorial Footer (only when there is clean vertical clearance)
    if (cardsBottom + 20.0f < hf - 32.0f) {
        MyString foot("7 Custom Data Structures:  DoublyLinkedList  |  Stack  |  HashTable  |  Trie  |  AVLTree  |  MaxHeap & MinHeap  |  WeightedGraph");
        float fw = measureText(foot, 11, false, false);
        drawText(foot, (wf - fw) * 0.5f, hf - 32.0f, 11, COL_MUTED, false, false);
    }
}

// ============================================================================
// Tab 0 — Answer State (Perplexity Answer Feed + Live Document Reader)
// ============================================================================

void GUIManager::drawAnswerView(float mx, float my) {
    float wf = static_cast<float>(winW);
    float hf = static_cast<float>(winH);
    const float margin = 24.0f;
    const float topY = 68.0f;

    suggRects.clear();
    heroCatRects.clear();
    presetRects.clear();
    sourceCardRects.clear();
    relatedChipRects.clear();
    relatedChipQueries.clear();

    // Compact Top Search Strip
    int backCount = app.getHistoryCount();
    MyString backLbl = MyString("Stack < Back (") + fmtInt(backCount) + MyString(")");
    float backW = measureText(backLbl, 12, false, true) + 24.0f;
    backBtnRect = ClickRect(margin, topY, backW, 40.0f);
    bool backHov = (backCount > 0) && backBtnRect.contains(mx, my);
    drawRoundedRect(margin, topY, backW, 40.0f, 10.0f,
                    backHov ? COL_ALT : COL_WHITE,
                    backHov ? COL_INK : COL_BORDER, 1.0f);
    drawText(backLbl, margin + 12.0f, topY + 12.0f, 12,
             backCount > 0 ? COL_INK : sf::Color(175, 178, 186), false, true);

    MyString activeCat = (categoryIdx >= 0 && categoryIdx < categoryOptions.size())
                         ? categoryOptions[categoryIdx] : MyString("All");
    MyString catLbl = MyString("Category: ") + activeCat;
    float catW = maxF(146.0f, measureText(catLbl, 12, false, true) + 26.0f);
    catBtnRect = ClickRect(wf - margin - catW, topY, catW, 40.0f);
    bool catHov = catBtnRect.contains(mx, my);
    sf::Color catCol = (categoryIdx == 0) ? COL_INK : categoryColor(activeCat);
    drawRoundedRect(catBtnRect.x, topY, catW, 40.0f, 10.0f,
                    catHov ? COL_ALT : COL_WHITE,
                    catHov ? catCol : COL_BORDER, 1.0f);
    drawText(catLbl, catBtnRect.x + 13.0f, topY + 12.0f, 12, catCol, false, true);

    float inX = margin + backW + 10.0f;
    float inW = catBtnRect.x - 10.0f - inX;
    inputRect = ClickRect(inX, topY, inW, 40.0f);
    drawRoundedRect(inX, topY, inW, 40.0f, 10.0f, COL_WHITE,
                    inputFocused ? COL_CORAL : COL_BORDER, inputFocused ? 1.5f : 1.0f);

    float askW = 68.0f;
    searchBtnRect = ClickRect(inX + inW - askW - 5.0f, topY + 5.0f, askW, 30.0f);
    bool askHov = searchBtnRect.contains(mx, my);
    drawRoundedRect(searchBtnRect.x, searchBtnRect.y, askW, 30.0f, 8.0f,
                    askHov ? sf::Color(206, 66, 39) : COL_CORAL, COL_CORAL, 0.0f);
    float aw = measureText(MyString("Ask"), 12, false, true);
    drawText(MyString("Ask"), searchBtnRect.x + (askW - aw) * 0.5f, searchBtnRect.y + 7.0f, 12, COL_WHITE, false, true);

    float maxInTextW = inW - askW - 30.0f;
    if (inputBuffer.isEmpty()) {
        MyString placeholder = inputFocused ? MyString("Ask a follow-up question...") : app.getCurrentQuery();
        if (placeholder.isEmpty()) placeholder = MyString("Ask a question...");
        MyString shownIn = fitTextToWidth(placeholder, 13, maxInTextW);
        drawText(shownIn, inX + 14.0f, topY + 11.0f, 13, COL_MUTED);
        if (inputFocused && std::fmod(caretTimer, 1.0f) < 0.55f) {
            sf::RectangleShape caret({1.6f, 18.0f});
            caret.setPosition({snapPx(inX + 13.0f), topY + 11.0f});
            caret.setFillColor(COL_CORAL);
            window.draw(caret);
        }
    } else {
        MyString shownIn = inputBuffer;
        while (shownIn.length() > 4 && measureText(shownIn, 13) > maxInTextW) {
            shownIn = shownIn.substr(1, shownIn.length() - 1);
        }
        drawText(shownIn, inX + 14.0f, topY + 11.0f, 13, COL_INK);
        if (inputFocused && std::fmod(caretTimer, 1.0f) < 0.55f) {
            float cxCaret = inX + 15.0f + measureText(shownIn, 13);
            sf::RectangleShape caret({1.6f, 18.0f});
            caret.setPosition({snapPx(cxCaret), topY + 11.0f});
            caret.setFillColor(COL_CORAL);
            window.draw(caret);
        }
    }

    // 2-Column Split Geometry
    const float colY = 122.0f;
    const float colH = hf - colY - 18.0f;
    const float gap = 18.0f;
    const float leftW = snapPx((wf - margin * 2.0f - gap) * 0.56f);
    const float rightX = margin + leftW + gap;
    const float rightW = wf - margin - rightX;

    // ------------------------------------------------------------------------
    // Left Column: Perplexity Answer Feed (Scrollable)
    // ------------------------------------------------------------------------
    feedViewRect = ClickRect(margin, colY, leftW, colH);
    sf::View prevView = pushViewport(window, winW, winH, margin, colY, leftW, colH);

    float fx = margin + 2.0f;
    float fw = leftW - 10.0f;
    float fy = colY + 2.0f - feedScrollY;
    float startY = fy;

    // 1. Question Heading (or Article Browse heading when opened from Library/Graph)
    bool browseOnly = app.getCurrentQuery().isEmpty();
    MyString headingText = browseOnly ? MyString("Knowledge Base Reader") : app.getCurrentQuery();
    MyString qWrapped = wrapText(headingText, 19, fw, 2, true);
    DynamicArray<MyString> qLines(4);
    splitLines(qWrapped, qLines);
    for (int i = 0; i < qLines.size(); ++i) {
        drawText(qLines[i], fx, fy, 19, COL_INK, false, true);
        fy += 26.0f;
    }
    fy += 6.0f;

    // 2. Collapsible Real DS Retrieval Trace Bar
    const SearchDiagnostics& diag = app.getDiagnostics();
    const CorpusStats& st = app.getStats();
    float traceH = 34.0f;
    traceToggleRect = ClickRect(fx, fy, fw, traceH);
    bool traceHov = feedViewRect.contains(mx, my) && traceToggleRect.contains(mx, my);
    drawRoundedRect(fx, fy, fw, traceH, 9.0f,
                    traceHov ? sf::Color(235, 232, 224) : COL_ALT, COL_BORDER, 1.0f);
    MyString catTag = diag.usedCategoryPartition
                      ? (app.getActiveCategory() + MyString(" [CatHash O(1)]"))
                      : MyString("All Categories");
    MyString traceSummary = MyString(traceExpanded ? "[v] Retrieval Trace  |  " : "[>] Retrieval Trace  |  ")
                          + fmtDouble(app.getLastSearchMs(), 2) + MyString(" ms  |  ")
                          + fmtInt(app.getResults().size()) + MyString(" hits  |  ")
                          + MyString("HashTable -> AND/OR -> MaxHeap  |  ")
                          + catTag;
    drawText(fitTextToWidth(traceSummary, 12, fw - 24.0f, true, false), fx + 12.0f, fy + 9.0f, 12, COL_MUTED, true, false);
    fy += traceH + 6.0f;

    if (traceExpanded) {
        float detailH = 56.0f;
        drawRoundedRect(fx, fy, fw, detailH, 9.0f, COL_WHITE, COL_BORDER, 1.0f);
        MyString line1 = MyString("Trie: ") + fmtDouble(app.getLastTrieMs(), 2) + MyString(" ms  |  ")
                       + MyString("BM25+MaxHeap: ") + fmtDouble(app.getLastSearchMs(), 2) + MyString(" ms  |  ")
                       + MyString("Graph BFS/Dijkstra: ") + fmtDouble(app.getLastGraphMs(), 2) + MyString(" ms  |  ")
                       + MyString("Reload: ") + fmtDouble(app.getLastReloadMs(), 1) + MyString(" ms");
        MyString line2 = MyString("Tokens: ") + fmtInt(diag.rawTokens) + MyString("/") + fmtInt(diag.activeTokens)
                       + MyString(" (pruned ") + fmtInt(diag.prunedStopwords) + MyString(")  |  ")
                       + MyString("AND: ") + fmtInt(diag.andCandidates) + MyString("  OR: ") + fmtInt(diag.orCandidates)
                       + MyString("  |  AVL H=") + fmtInt(st.avlHeight) + MyString(" (") + fmtInt(st.avlRotations)
                       + MyString(" rot)  |  Hash Coll: ") + fmtInt(st.hashCollisions);
        drawText(fitTextToWidth(line1, 11, fw - 24.0f, true, false), fx + 12.0f, fy + 10.0f, 11, COL_INK, true, false);
        drawText(fitTextToWidth(line2, 11, fw - 24.0f, true, false), fx + 12.0f, fy + 31.0f, 11, COL_MUTED, true, false);
        fy += detailH + 10.0f;
    } else {
        fy += 6.0f;
    }

    // 3. Synthesized Answer Card
    const ExtractiveAnswer& ans = app.getAnswer();
    MyString cardBodyText = browseOnly
        ? MyString("Browsing an article opened from the AVL Library or Knowledge Graph. Type any question in the search bar above to synthesize a grounded, cited answer.")
        : ans.answerText;
    MyString ansWrapped = wrapText(cardBodyText, 14, fw - 36.0f, 0);
    DynamicArray<MyString> ansLines(16);
    splitLines(ansWrapped, ansLines);
    float cardH = 62.0f + static_cast<float>(ansLines.size()) * 22.0f + 16.0f;
    drawElevatedCard(fx, fy, fw, cardH, 14.0f, COL_WHITE, COL_BORDER, 1.0f);

    // Answer Card Header Row
    if (browseOnly) {
        drawPill(MyString("Article Browse Mode"), fx + 16.0f, fy + 14.0f, 26.0f,
                 COL_COBALT_BG, sf::Color(196, 218, 252), COL_COBALT, 11, 10.0f, true);
    } else if (ans.hasAnswer) {
        float ansPillW = drawPill(MyString("Grounded Offline Answer"), fx + 16.0f, fy + 14.0f, 26.0f,
                                  COL_EMERALD_BG, sf::Color(178, 230, 203), COL_EMERALD, 11, 10.0f, true);
        if (fw > 460.0f) {
            drawPill(MyString("MaxHeap Top-K"), fx + 24.0f + ansPillW, fy + 14.0f, 26.0f,
                     COL_COBALT_BG, sf::Color(196, 218, 252), COL_COBALT, 10, 8.0f, true);
        }
    } else {
        drawPill(MyString("No Direct Match"), fx + 16.0f, fy + 14.0f, 26.0f,
                 COL_CORAL_BG, sf::Color(242, 188, 176), COL_CORAL, 11, 10.0f, true);
    }

    // Right actions inside Answer Card header: Explore in Graph -> & Listen/Stop
    exploreGraphBtnRect = ClickRect();
    voiceBtnRect = ClickRect();
    if (ans.hasAnswer || app.getReaderDocIdx() >= 0) {
        MyString graphBtnLbl("Explore in Graph ->");
        float gbW = measureText(graphBtnLbl, 11, false, true) + 20.0f;
        exploreGraphBtnRect = ClickRect(fx + fw - gbW - 14.0f, fy + 14.0f, gbW, 26.0f);
        bool gbHov = feedViewRect.contains(mx, my) && exploreGraphBtnRect.contains(mx, my);
        drawRoundedRect(exploreGraphBtnRect.x, exploreGraphBtnRect.y, gbW, 26.0f, 8.0f,
                        gbHov ? COL_CORAL_BG : COL_ALT,
                        gbHov ? COL_CORAL : COL_BORDER, 1.0f);
        drawText(graphBtnLbl, exploreGraphBtnRect.x + 10.0f, exploreGraphBtnRect.y + 6.0f, 11,
                 gbHov ? COL_CORAL : COL_INK, false, true);
    }

    if (ans.hasAnswer) {
        bool speaking = app.isSpeaking();
        MyString voiceLbl(speaking ? "Stop Voice" : "Listen");
        float vbW = measureText(voiceLbl, 11, false, true) + 22.0f;
        float rightAnchor = (exploreGraphBtnRect.w > 0.0f) ? (exploreGraphBtnRect.x - vbW - 8.0f) : (fx + fw - vbW - 14.0f);
        voiceBtnRect = ClickRect(rightAnchor, fy + 14.0f, vbW, 26.0f);
        bool vbHov = feedViewRect.contains(mx, my) && voiceBtnRect.contains(mx, my);
        drawRoundedRect(voiceBtnRect.x, voiceBtnRect.y, vbW, 26.0f, 8.0f,
                        speaking ? COL_CORAL_BG : (vbHov ? COL_COBALT_BG : COL_ALT),
                        speaking ? COL_CORAL : (vbHov ? COL_COBALT : COL_BORDER), 1.0f);
        drawText(voiceLbl, voiceBtnRect.x + 11.0f, voiceBtnRect.y + 6.0f, 11,
                 speaking ? COL_CORAL : (vbHov ? COL_COBALT : COL_INK), false, true);
    }

    // Answer Prose
    float ay = fy + 54.0f;
    for (int i = 0; i < ansLines.size(); ++i) {
        drawText(ansLines[i], fx + 18.0f, ay, 14, COL_INK, false, false);
        ay += 22.0f;
    }
    fy += cardH + 18.0f;

    // 4. Sources Grid (Clickable Numbered Cards)
    if (!ans.citations.isEmpty()) {
        drawText(MyString("SOURCES"), fx + 2.0f, fy, 11, COL_MUTED, false, true);
        fy += 20.0f;

        float sGap = 12.0f;
        float sCardW = (fw - sGap) * 0.5f;
        float sCardH = 78.0f;
        int citeCount = ans.citations.size();
        for (int i = 0; i < citeCount; ++i) {
            const Citation& c = ans.citations[i];
            int row = i / 2;
            int col = i % 2;
            float sx = fx + static_cast<float>(col) * (sCardW + sGap);
            float sy = fy + static_cast<float>(row) * (sCardH + sGap);
            ClickRect cr(sx, sy, sCardW, sCardH);
            sourceCardRects.pushBack(cr);

            bool isOpen = (c.docIdx == app.getReaderDocIdx());
            bool hov = feedViewRect.contains(mx, my) && cr.contains(mx, my);
            drawElevatedCard(sx, sy, sCardW, sCardH, 11.0f, COL_WHITE,
                             isOpen ? COL_CORAL : (hov ? COL_COBALT : COL_BORDER),
                             isOpen ? 1.8f : 1.0f);

            // Numbered badge [1], [2]...
            MyString numStr = MyString("[") + fmtInt(c.num) + MyString("]");
            drawPill(numStr, sx + 12.0f, sy + 12.0f, 22.0f,
                     isOpen ? COL_CORAL_BG : COL_COBALT_BG,
                     isOpen ? COL_CORAL : sf::Color(196, 218, 252),
                     isOpen ? COL_CORAL : COL_COBALT, 11, 8.0f, true);

            // Category pill on right of top row
            sf::Color catC = categoryColor(c.category);
            sf::Color catBg = categoryBgColor(c.category);
            float cpW = measureText(c.category, 10, false, true) + 16.0f;
            drawPill(c.category, sx + sCardW - cpW - 10.0f, sy + 13.0f, 20.0f, catBg, catBg, catC, 10, 8.0f, true);

            // Title & Author/Source metadata
            int maxTitleChars = static_cast<int>((sCardW - 26.0f) / 7.2f);
            drawText(truncateStr(c.title, maxTitleChars), sx + 12.0f, sy + 39.0f, 13, COL_INK, false, true);
            MyString meta = c.author + MyString(" (") + fmtInt(c.year) + MyString(") | ") + c.source;
            int maxMetaChars = static_cast<int>((sCardW - 26.0f) / 6.0f);
            drawText(truncateStr(meta, maxMetaChars), sx + 12.0f, sy + 57.0f, 11, COL_MUTED, false, false);
        }
        int rows = (citeCount + 1) / 2;
        fy += static_cast<float>(rows) * (sCardH + sGap) + 8.0f;
    }

    // 5. Related Concepts Chips (from Graph BFS, shown when we have an answer or active article)
    const DynamicArray<GraphRec>& recs = app.getGraphRecommendations();
    if ((ans.hasAnswer || browseOnly) && !recs.isEmpty()) {
        drawText(MyString("RELATED CONCEPTS"), fx + 2.0f, fy, 11, COL_MUTED, false, true);
        fy += 22.0f;

        float rx = fx;
        float rowH = 32.0f;
        int shownRecs = recs.size() < 6 ? recs.size() : 6;
        for (int i = 0; i < shownRecs; ++i) {
            MyString label = truncateStr(recs[i].title, 34);
            float chipW = measureText(label, 12, false, false) + 38.0f;
            if (rx + chipW > fx + fw && rx > fx) {
                rx = fx;
                fy += rowH + 8.0f;
            }
            ClickRect r(rx, fy, chipW, rowH);
            relatedChipRects.pushBack(r);
            relatedChipQueries.pushBack(recs[i].title);
            bool hov = feedViewRect.contains(mx, my) && r.contains(mx, my);
            drawRoundedRect(rx, fy, chipW, rowH, 16.0f,
                            hov ? COL_CORAL_BG : COL_WHITE,
                            hov ? COL_CORAL : COL_BORDER, 1.0f);

            sf::CircleShape dot(3.8f);
            dot.setOrigin({3.8f, 3.8f});
            dot.setPosition({rx + 14.0f, fy + rowH * 0.5f});
            dot.setFillColor(categoryColor(recs[i].category));
            window.draw(dot);

            drawText(label, rx + 24.0f, fy + 8.0f, 12, hov ? COL_CORAL : COL_INK, false, false);
            rx += chipW + 8.0f;
        }
        fy += rowH + 18.0f;
    }

    feedContentH = maxF(0.0f, (fy - startY) - colH + 16.0f);
    feedScrollY = clampF(feedScrollY, 0.0f, feedContentH);

    // Subtle Scrollbar for Left Feed
    if (feedContentH > 4.0f) {
        float barH = maxF(32.0f, colH * (colH / (colH + feedContentH)));
        float barY = colY + (feedScrollY / feedContentH) * (colH - barH);
        drawRoundedRect(margin + leftW - 5.0f, barY, 4.0f, barH, 2.0f, sf::Color(200, 195, 185), sf::Color::Transparent, 0.0f);
    }

    window.setView(prevView);

    // ------------------------------------------------------------------------
    // Right Column: Live Document Reader
    // ------------------------------------------------------------------------
    drawDocumentReader(rightX, colY, rightW, colH, mx, my);

    // Floating Trie Autocomplete Bar (drawn above columns when typing)
    if (!suggestions.isEmpty() && inputFocused) {
        float dropY = topY + 44.0f;
        drawElevatedCard(inX, dropY, inW, 38.0f, 10.0f, COL_WHITE, COL_BORDER, 1.0f);
        float sx = inX + 12.0f;
        drawText(MyString("Trie:"), sx, dropY + 11.0f, 11, COL_MUTED, true, true);
        sx += 40.0f;
        for (int i = 0; i < suggestions.size() && i < 6; ++i) {
            float pw = measureText(suggestions[i], 12, false, false) + 20.0f;
            if (sx + pw > inX + inW - 10.0f) break;
            ClickRect r(sx, dropY + 6.0f, pw, 26.0f);
            suggRects.pushBack(r);
            bool hov = r.contains(mx, my);
            drawPill(suggestions[i], sx, dropY + 6.0f, 26.0f,
                     hov ? COL_CORAL_BG : COL_ALT,
                     hov ? COL_CORAL : COL_BORDER,
                     hov ? COL_CORAL : COL_INK, 12, 10.0f, false);
            sx += pw + 6.0f;
        }
    }
}

void GUIManager::drawDocumentReader(float x, float y, float w, float h, float mx, float my) {
    (void)mx;
    (void)my;
    drawElevatedCard(x, y, w, h, 14.0f, COL_WHITE, COL_BORDER, 1.0f);

    const DynamicArray<SentenceNode*>& sents = app.getReaderSentences();
    int highlightId = app.getReaderHighlightId();
    int docIdx = app.getReaderDocIdx();

    if (sents.isEmpty()) {
        drawText(MyString("DOCUMENT READER"), x + 20.0f, y + 20.0f, 11, COL_MUTED, false, true);
        MyString emptyMsg = wrapText(
            MyString("Select any numbered citation card on the left or open an article from Library (AVL) to inspect the full cited source."),
            13, w - 40.0f, 4);
        drawText(emptyMsg, x + 20.0f, y + 54.0f, 13, COL_MUTED, false, false);
        readerViewRect = ClickRect(x, y, w, h);
        readerContentH = 0.0f;
        return;
    }

    const SentenceNode* meta = sents[0];
    float hy = y + 16.0f;

    // Header Row: Category pill + Source (Year) + Reader label
    sf::Color cCol = categoryColor(meta->category);
    sf::Color cBg = categoryBgColor(meta->category);
    float cw = drawPill(meta->category, x + 18.0f, hy, 22.0f, cBg, cBg, cCol, 11, 10.0f, true);
    MyString srcYear = meta->source + MyString(" (") + fmtInt(meta->year) + MyString(")");
    drawText(truncateStr(srcYear, 34), x + 26.0f + cw, hy + 4.0f, 11, COL_MUTED, false, false);
    MyString readerTag = MyString("DLL | ") + fmtInt(sents.size()) + MyString(" sents");
    float rtw = measureText(readerTag, 10, true, true);
    drawText(readerTag, x + w - rtw - 18.0f, hy + 5.0f, 10, COL_MUTED, true, true);
    hy += 30.0f;

    // Article Title (up to 2 lines)
    MyString titleWrap = wrapText(meta->docTitle, 17, w - 36.0f, 2, true);
    DynamicArray<MyString> titleLines(3);
    splitLines(titleWrap, titleLines);
    for (int i = 0; i < titleLines.size(); ++i) {
        drawText(titleLines[i], x + 18.0f, hy, 17, COL_INK, false, true);
        hy += 23.0f;
    }
    hy += 2.0f;

    // Author & URL
    drawText(truncateStr(MyString("By ") + meta->author, 64), x + 18.0f, hy, 12, COL_MUTED, false, false);
    hy += 18.0f;
    if (!meta->url.isEmpty()) {
        int maxUrlChars = static_cast<int>((w - 36.0f) / 6.6f);
        drawText(truncateStr(meta->url, maxUrlChars), x + 18.0f, hy, 11, COL_COBALT, true, false);
        hy += 18.0f;
    }
    hy += 6.0f;

    sf::RectangleShape div({w - 36.0f, 1.0f});
    div.setPosition({x + 18.0f, hy});
    div.setFillColor(COL_BORDER);
    window.draw(div);
    hy += 10.0f;

    // Scrollable Sentences Area
    float bodyH = maxF(40.0f, y + h - hy - 12.0f);
    readerViewRect = ClickRect(x + 6.0f, hy, w - 12.0f, bodyH);

    // Auto-scroll to cited sentence when selection changes
    if (docIdx != lastReaderDocIdx || highlightId != lastReaderHighlightId) {
        lastReaderDocIdx = docIdx;
        lastReaderHighlightId = highlightId;
        float probeY = 0.0f;
        float targetScroll = 0.0f;
        for (int i = 0; i < sents.size(); ++i) {
            bool isCited = (sents[i]->sentenceId == highlightId);
            MyString wr = wrapText(sents[i]->text, 13, w - 52.0f, 0);
            DynamicArray<MyString> ls(8);
            splitLines(wr, ls);
            float sh = static_cast<float>(ls.size()) * 20.0f + (isCited ? 34.0f : 12.0f);
            if (isCited) {
                targetScroll = maxF(0.0f, probeY - 18.0f);
                break;
            }
            probeY += sh;
        }
        readerScrollY = targetScroll;
    }

    sf::View prevView = pushViewport(window, winW, winH, readerViewRect.x, readerViewRect.y,
                                     readerViewRect.w, readerViewRect.h);
    float sy = hy + 4.0f - readerScrollY;
    float startY = sy;

    for (int i = 0; i < sents.size(); ++i) {
        const SentenceNode* s = sents[i];
        bool isCited = (s->sentenceId == highlightId);
        MyString wr = wrapText(s->text, 13, w - 54.0f, 0);
        DynamicArray<MyString> lines(8);
        splitLines(wr, lines);
        float textH = static_cast<float>(lines.size()) * 20.0f;

        if (isCited) {
            float boxH = textH + 34.0f;
            drawRoundedRect(x + 14.0f, sy, w - 32.0f, boxH, 9.0f, COL_CORAL_BG, sf::Color(244, 198, 188), 1.0f);
            drawRoundedRect(x + 14.0f, sy + 2.0f, 4.0f, boxH - 4.0f, 2.0f, COL_CORAL, COL_CORAL, 0.0f);
            drawText(MyString("CITED PASSAGE"), x + 28.0f, sy + 8.0f, 10, COL_CORAL, false, true);
            float ty = sy + 24.0f;
            for (int li = 0; li < lines.size(); ++li) {
                drawText(lines[li], x + 28.0f, ty, 13, COL_INK, false, false);
                ty += 20.0f;
            }
            sy += boxH + 10.0f;
        } else {
            for (int li = 0; li < lines.size(); ++li) {
                drawText(lines[li], x + 20.0f, sy, 13, sf::Color(48, 54, 66), false, false);
                sy += 20.0f;
            }
            sy += 10.0f;
        }
    }

    readerContentH = maxF(0.0f, (sy - startY) - bodyH + 16.0f);
    readerScrollY = clampF(readerScrollY, 0.0f, readerContentH);

    if (readerContentH > 4.0f) {
        float barH = maxF(30.0f, bodyH * (bodyH / (bodyH + readerContentH)));
        float barY = hy + (readerScrollY / readerContentH) * (bodyH - barH);
        drawRoundedRect(x + w - 12.0f, barY, 4.0f, barH, 2.0f, sf::Color(200, 195, 185), sf::Color::Transparent, 0.0f);
    }

    window.setView(prevView);
}

// ============================================================================
// Overlay Side Drawer: Library (AVL A-Z) & History (DoublyLinkedList + Stack)
// ============================================================================

void GUIManager::drawOverlayDrawer(float mx, float my) {
    if (drawerMode == 0) return;
    float wf = static_cast<float>(winW);
    float hf = static_cast<float>(winH);

    // Warm Scrim
    sf::RectangleShape scrim({wf, hf - 56.0f});
    scrim.setPosition({0.0f, 56.0f});
    scrim.setFillColor(sf::Color(24, 27, 34, 65));
    window.draw(scrim);

    float dw = minF(430.0f, wf - 40.0f);
    float dx = wf - dw;
    float dy = 56.0f;
    float dh = hf - 56.0f;
    drawerPanelRect = ClickRect(dx, dy, dw, dh);

    sf::RectangleShape panel({dw, dh});
    panel.setPosition({dx, dy});
    panel.setFillColor(COL_WHITE);
    window.draw(panel);

    sf::RectangleShape leftBorder({1.0f, dh});
    leftBorder.setPosition({dx, dy});
    leftBorder.setFillColor(COL_BORDER);
    window.draw(leftBorder);

    // Drawer Header
    MyString title = (drawerMode == 1) ? MyString("Article Library (A-Z)") : MyString("Search History");
    drawText(title, dx + 20.0f, dy + 18.0f, 18, COL_INK, false, true);

    drawerCloseRect = ClickRect(dx + dw - 44.0f, dy + 14.0f, 28.0f, 28.0f);
    bool closeHov = drawerCloseRect.contains(mx, my);
    drawRoundedRect(drawerCloseRect.x, drawerCloseRect.y, 28.0f, 28.0f, 7.0f,
                    closeHov ? COL_CORAL_BG : COL_ALT, closeHov ? COL_CORAL : COL_BORDER, 1.0f);
    drawText(MyString("X"), drawerCloseRect.x + 9.0f, drawerCloseRect.y + 6.0f, 12,
             closeHov ? COL_CORAL : COL_INK, false, true);

    if (drawerMode == 1) {
        const AVLTree& avl = app.getAvlTree();
        MyString badge = MyString("AVL Tree  |  ") + fmtInt(avl.size()) + MyString(" Docs  |  Height ")
                       + fmtInt(avl.getHeight()) + MyString("  |  ") + fmtInt(avl.getRotationCount())
                       + MyString(" rotations");
        drawPill(badge, dx + 20.0f, dy + 48.0f, 24.0f, COL_EMERALD_BG, sf::Color(178, 230, 203),
                 COL_EMERALD, 11, 10.0f, true);
    } else {
        MyString badge = MyString("DoublyLinkedList + Stack  |  ")
                       + fmtInt(app.getQueryHistory().size()) + MyString(" Queries");
        drawPill(badge, dx + 20.0f, dy + 48.0f, 24.0f, COL_COBALT_BG, sf::Color(196, 218, 252),
                 COL_COBALT, 11, 10.0f, true);
    }

    sf::RectangleShape hsep({dw - 40.0f, 1.0f});
    hsep.setPosition({dx + 20.0f, dy + 84.0f});
    hsep.setFillColor(COL_BORDER);
    window.draw(hsep);

    // Scrollable Drawer Items
    float listY = dy + 94.0f;
    float listH = dh - 106.0f;
    drawerViewRect = ClickRect(dx + 8.0f, listY, dw - 16.0f, listH);
    drawerItemRects.clear();
    drawerDocIds.clear();

    sf::View prevView = pushViewport(window, winW, winH, drawerViewRect.x, drawerViewRect.y,
                                     drawerViewRect.w, drawerViewRect.h);
    float iy = listY + 2.0f - drawerScrollY;
    float startY = iy;

    if (drawerMode == 1) {
        const DynamicArray<DocSummary>& docs = app.getSortedDocuments();
        for (int i = 0; i < docs.size(); ++i) {
            const DocSummary& d = docs[i];
            float itemH = 62.0f;
            ClickRect r(dx + 16.0f, iy, dw - 36.0f, itemH);
            drawerItemRects.pushBack(r);
            drawerDocIds.pushBack(d.docIdx);

            bool active = (d.docIdx == app.getReaderDocIdx());
            bool hov = drawerViewRect.contains(mx, my) && r.contains(mx, my);
            drawRoundedRect(r.x, r.y, r.w, itemH, 10.0f,
                            active ? COL_CORAL_BG : (hov ? COL_ALT : COL_WHITE),
                            active ? COL_CORAL : COL_BORDER, active ? 1.4f : 1.0f);

            sf::CircleShape dot(4.0f);
            dot.setOrigin({4.0f, 4.0f});
            dot.setPosition({r.x + 14.0f, r.y + 20.0f});
            dot.setFillColor(categoryColor(d.category));
            window.draw(dot);

            drawText(truncateStr(d.title, 42), r.x + 26.0f, r.y + 11.0f, 13, COL_INK, false, true);
            MyString sub = truncateStr(d.author, 28) + MyString(" (") + fmtInt(d.year) + MyString(")  |  ") + d.category;
            drawText(truncateStr(sub, 52), r.x + 26.0f, r.y + 34.0f, 11, COL_MUTED, false, false);
            iy += itemH + 8.0f;
        }
    } else {
        const DynamicArray<QueryHistoryItem>& hist = app.getQueryHistory();
        if (hist.isEmpty()) {
            drawText(MyString("No searches yet. Ask a question to populate history."),
                     dx + 22.0f, iy + 12.0f, 13, COL_MUTED, false, false);
        }
        for (int i = 0; i < hist.size(); ++i) {
            const QueryHistoryItem& h = hist[i];
            float itemH = 68.0f;
            ClickRect r(dx + 16.0f, iy, dw - 36.0f, itemH);
            drawerItemRects.pushBack(r);
            drawerDocIds.pushBack(i);

            bool hov = drawerViewRect.contains(mx, my) && r.contains(mx, my);
            drawRoundedRect(r.x, r.y, r.w, itemH, 10.0f,
                            hov ? COL_COBALT_BG : COL_WHITE,
                            hov ? COL_COBALT : COL_BORDER, 1.0f);

            drawText(truncateStr(h.query, 44), r.x + 14.0f, r.y + 10.0f, 13, COL_INK, false, true);
            MyString m1 = fmtInt(h.hitCount) + MyString(" hits  |  ") + fmtDouble(h.latencyMs, 2)
                        + MyString(" ms  |  ") + (h.category.isEmpty() ? MyString("All") : h.category);
            drawText(m1, r.x + 14.0f, r.y + 30.0f, 11, COL_MUTED, true, false);
            if (!h.topDocTitle.isEmpty()) {
                drawText(MyString("Top: ") + truncateStr(h.topDocTitle, 42), r.x + 14.0f, r.y + 47.0f, 11, COL_COBALT, false, false);
            }
            iy += itemH + 8.0f;
        }
    }

    drawerContentH = maxF(0.0f, (iy - startY) - listH + 14.0f);
    drawerScrollY = clampF(drawerScrollY, 0.0f, drawerContentH);
    if (drawerContentH > 4.0f) {
        float barH = maxF(28.0f, listH * (listH / (listH + drawerContentH)));
        float barY = listY + (drawerScrollY / drawerContentH) * (listH - barH);
        drawRoundedRect(dx + dw - 10.0f, barY, 4.0f, barH, 2.0f, sf::Color(200, 195, 185), sf::Color::Transparent, 0.0f);
    }
    window.setView(prevView);
}

// ============================================================================
// Tab 1 — Connected Concept Knowledge Graph (BFS + Dijkstra)
// ============================================================================

void GUIManager::drawGraphTab(float mx, float my) {
    float wf = static_cast<float>(winW);
    float hf = static_cast<float>(winH);
    const float margin = 24.0f;
    const float topY = 70.0f;
    const float bodyH = hf - topY - 18.0f;
    const float gap = 18.0f;
    const float leftW = snapPx((wf - margin * 2.0f - gap) * 0.68f);
    const float rightX = margin + leftW + gap;
    const float rightW = wf - margin - rightX;

    graphNodeRects.clear();
    graphNodeIds.clear();
    graphRecRects.clear();
    graphRecIds.clear();
    dijkstraStepRects.clear();
    dijkstraStepIds.clear();

    const WeightedGraph& g = app.getGraph();
    int centerIdx = app.getActiveGraphDocIdx();
    if (centerIdx < 0 || centerIdx >= g.getNodeCount()) centerIdx = 0;

    // ------------------------------------------------------------------------
    // Left Canvas: 2-Ring Concentric BFS Concept Graph
    // ------------------------------------------------------------------------
    drawElevatedCard(margin, topY, leftW, bodyH, 14.0f, COL_WHITE, COL_BORDER, 1.0f);
    drawDotGrid(margin + 4.0f, topY + 48.0f, leftW - 8.0f, bodyH - 54.0f);

    MyString graphHeading("Connected Concept Knowledge Graph");
    drawText(graphHeading, margin + 18.0f, topY + 14.0f, 16, COL_INK, false, true);

    // Category Legend
    const char* legNames[4] = { "AI & NLP", "DSA", "Databases & IR", "Systems" };
    float lx = margin + 18.0f + measureText(graphHeading, 16, false, true) + 22.0f;
    for (int i = 0; i < 4; ++i) {
        MyString ln(legNames[i]);
        sf::CircleShape d(4.5f);
        d.setOrigin({4.5f, 4.5f});
        d.setPosition({lx, topY + 24.0f});
        d.setFillColor(categoryColor(ln));
        window.draw(d);
        drawText(ln, lx + 8.0f, topY + 16.0f, 11, COL_MUTED, false, false);
        lx += measureText(ln, 11) + 24.0f;
    }

    MyString hint("L-Click: Focus  |  R-Click: Dijkstra Target");
    float hintW = measureText(hint, 11);
    if (lx + hintW < margin + leftW - 14.0f) {
        drawText(hint, margin + leftW - hintW - 16.0f, topY + 16.0f, 11, COL_MUTED, false, false);
    }

    sf::RectangleShape hdiv({leftW - 36.0f, 1.0f});
    hdiv.setPosition({margin + 18.0f, topY + 46.0f});
    hdiv.setFillColor(COL_BORDER);
    window.draw(hdiv);

    if (g.getNodeCount() > 0) {
        float cx = margin + leftW * 0.5f;
        float cy = topY + 48.0f + (bodyH - 48.0f) * 0.5f;
        float r1 = minF(leftW * 0.27f, (bodyH - 80.0f) * 0.27f);
        float r2 = minF(leftW * 0.43f, (bodyH - 80.0f) * 0.44f);

        // Concentric Ring Guides
        float ringRadii[2] = { r1, r2 };
        for (int ri = 0; ri < 2; ++ri) {
            sf::CircleShape ring(ringRadii[ri], 72);
            ring.setOrigin({ringRadii[ri], ringRadii[ri]});
            ring.setPosition({cx, cy});
            ring.setFillColor(sf::Color::Transparent);
            ring.setOutlineColor(COL_RING);
            ring.setOutlineThickness(1.2f);
            window.draw(ring);
        }

        // Collect Ring 1 (hop 1) and Ring 2 (hop >= 2) nodes + Dijkstra trail nodes
        DynamicArray<int> ring1(8), ring2(12);
        const DynamicArray<GraphRec>& recs = app.getGraphRecommendations();
        const DynamicArray<int>& trail = app.getDijkstraTrail();

        for (int i = 0; i < recs.size(); ++i) {
            int id = recs[i].docIdx;
            if (id == centerIdx) continue;
            if (recs[i].hops == 1 && ring1.size() < 6) {
                if (!containsInt(ring1, id)) ring1.pushBack(id);
            } else if (ring2.size() < 9) {
                if (!containsInt(ring1, id) && !containsInt(ring2, id)) ring2.pushBack(id);
            }
        }
        // Ensure all Dijkstra trail nodes are visible
        for (int i = 0; i < trail.size(); ++i) {
            int id = trail[i];
            if (id == centerIdx || containsInt(ring1, id) || containsInt(ring2, id)) continue;
            if (ring2.size() < 9) ring2.pushBack(id);
        }
        // Populate outer Ring 2 with 2-hop semantic neighbors of Ring 1
        for (int i = 0; i < ring1.size() && ring2.size() < 8; ++i) {
            const DocNode& r1Node = g.getNode(ring1[i]);
            for (int e = 0; e < r1Node.adj.size() && ring2.size() < 8; ++e) {
                int cand = r1Node.adj[e].targetIdx;
                if (cand == centerIdx || containsInt(ring1, cand) || containsInt(ring2, cand)) continue;
                ring2.pushBack(cand);
            }
        }

        DynamicArray<int> visIds(20);
        DynamicArray<float> visX(20), visY(20), visRad(20);
        visIds.pushBack(centerIdx); visX.pushBack(cx); visY.pushBack(cy); visRad.pushBack(25.0f);

        const double PI = 3.14159265358979323846;
        for (int i = 0; i < ring1.size(); ++i) {
            double a = -PI * 0.5 + (2.0 * PI * static_cast<double>(i)) / static_cast<double>(ring1.size());
            visIds.pushBack(ring1[i]);
            visX.pushBack(cx + r1 * static_cast<float>(std::cos(a)));
            visY.pushBack(cy + r1 * static_cast<float>(std::sin(a)));
            visRad.pushBack(18.0f);
        }
        for (int i = 0; i < ring2.size(); ++i) {
            double a = -PI * 0.5 + (PI / static_cast<double>(maxF(1.0f, static_cast<float>(ring2.size()))))
                     + (2.0 * PI * static_cast<double>(i)) / static_cast<double>(ring2.size());
            visIds.pushBack(ring2[i]);
            visX.pushBack(cx + r2 * static_cast<float>(std::cos(a)));
            visY.pushBack(cy + r2 * static_cast<float>(std::sin(a)));
            visRad.pushBack(15.0f);
        }

        // Draw Edges
        DynamicArray<float> labelX(8), labelY(8);
        DynamicArray<MyString> labelText(8);
        DynamicArray<bool> labelAmber(8);

        for (int i = 0; i < visIds.size(); ++i) {
            int u = visIds[i];
            const DocNode& nodeU = g.getNode(u);
            for (int e = 0; e < nodeU.adj.size(); ++e) {
                int v = nodeU.adj[e].targetIdx;
                if (v <= u) continue;
                int j = -1;
                for (int k = 0; k < visIds.size(); ++k) {
                    if (visIds[k] == v) { j = k; break; }
                }
                if (j < 0) continue;

                bool onDijk = isDijkstraEdge(trail, u, v);
                if (onDijk) {
                    drawThickLine(visX[i], visY[i], visX[j], visY[j], 6.5f, sf::Color(186, 117, 14, 48));
                    drawThickLine(visX[i], visY[i], visX[j], visY[j], 3.0f, COL_AMBER);
                } else {
                    float thick = (u == centerIdx || v == centerIdx) ? 1.8f : 1.1f;
                    drawThickLine(visX[i], visY[i], visX[j], visY[j], thick, COL_EDGE);
                }

                // Queue concise topic pill for Dijkstra edges & top direct edges
                if (!nodeU.adj[e].sharedTopics.isEmpty() && (onDijk || (u == centerIdx && labelText.size() < 4))) {
                    float mxE = (visX[i] + visX[j]) * 0.5f;
                    float myE = (visY[i] + visY[j]) * 0.5f;
                    bool clash = (std::fabs(mxE - cx) < 96.0f && std::fabs(myE - (cy + 36.0f)) < 34.0f);
                    for (int li = 0; !clash && li < labelX.size(); ++li) {
                        if (std::fabs(labelX[li] - mxE) < 88.0f && std::fabs(labelY[li] - myE) < 26.0f) {
                            clash = true;
                        }
                    }
                    if (!clash) {
                        labelX.pushBack(mxE);
                        labelY.pushBack(myE);
                        labelText.pushBack(truncateStr(nodeU.adj[e].sharedTopics, 18));
                        labelAmber.pushBack(onDijk);
                    }
                }
            }
        }

        // Draw Edge Topic Labels
        for (int i = 0; i < labelText.size(); ++i) {
            float lw = measureText(labelText[i], 10, false, labelAmber[i]) + 14.0f;
            drawRoundedRect(labelX[i] - lw * 0.5f, labelY[i] - 9.0f, lw, 18.0f, 9.0f,
                            labelAmber[i] ? COL_AMBER_BG : COL_WHITE,
                            labelAmber[i] ? COL_AMBER : COL_BORDER, 1.0f);
            drawText(labelText[i], labelX[i] - lw * 0.5f + 7.0f, labelY[i] - 7.0f, 10,
                     labelAmber[i] ? COL_AMBER : COL_MUTED, false, labelAmber[i]);
        }

        // Draw Nodes + Crisp Title Pills
        for (int i = 0; i < visIds.size(); ++i) {
            int id = visIds[i];
            const DocNode& nd = g.getNode(id);
            float nx = visX[i], ny = visY[i], rad = visRad[i];
            bool isCenter = (id == centerIdx);
            bool onDijk = containsInt(trail, id);
            ClickRect nr(nx - rad - 6.0f, ny - rad - 6.0f, (rad + 6.0f) * 2.0f, (rad + 6.0f) * 2.0f);
            graphNodeRects.pushBack(nr);
            graphNodeIds.pushBack(id);
            bool hov = nr.contains(mx, my);

            // Soft drop shadow
            sf::CircleShape sh(rad + 1.0f, 36);
            sh.setOrigin({rad + 1.0f, rad + 1.0f});
            sh.setPosition({nx, ny + 3.0f});
            sh.setFillColor(sf::Color(24, 27, 34, 24));
            window.draw(sh);

            // Dijkstra Amber Halo
            if (onDijk) {
                sf::CircleShape halo(rad + 5.0f, 36);
                halo.setOrigin({rad + 5.0f, rad + 5.0f});
                halo.setPosition({nx, ny});
                halo.setFillColor(sf::Color(186, 117, 14, 34));
                halo.setOutlineColor(COL_AMBER);
                halo.setOutlineThickness(2.0f);
                window.draw(halo);
            }

            sf::Color fill = categoryColor(nd.category);
            sf::CircleShape c(rad, 36);
            c.setOrigin({rad, rad});
            c.setPosition({nx, ny});
            c.setFillColor(fill);
            c.setOutlineColor(hov ? COL_INK : COL_WHITE);
            c.setOutlineThickness(isCenter ? 3.5f : 2.5f);
            window.draw(c);

            // Doc index label inside circle
            MyString num = fmtInt(id + 1);
            float nw = measureText(num, isCenter ? 13 : 10, false, true);
            drawText(num, nx - nw * 0.5f, ny - (isCenter ? 8.0f : 6.5f),
                     isCenter ? 13 : 10, COL_WHITE, false, true);

            // Short title pill below node
            MyString shortTitle = truncateStr(nd.title, isCenter ? 28 : 20);
            unsigned int fsz = isCenter ? 11 : 10;
            float tw = measureText(shortTitle, fsz, false, isCenter) + 14.0f;
            float lxPill = clampF(nx - tw * 0.5f, margin + 8.0f, margin + leftW - tw - 8.0f);
            float lyPill = ny + rad + 6.0f;
            drawRoundedRect(lxPill, lyPill, tw, 20.0f, 7.0f, COL_WHITE,
                            isCenter ? fill : (onDijk ? COL_AMBER : COL_BORDER), isCenter ? 1.4f : 1.0f);
            drawText(shortTitle, lxPill + 7.0f, lyPill + 3.0f, fsz, COL_INK, false, isCenter);
        }
    }

    // ------------------------------------------------------------------------
    // Right Sidebar: Active Article + Dijkstra Path + BFS Related List
    // ------------------------------------------------------------------------
    float ry = topY;

    // 1. Active Article Card
    float activeH = 176.0f;
    drawElevatedCard(rightX, ry, rightW, activeH, 14.0f, COL_WHITE, COL_BORDER, 1.0f);
    if (g.getNodeCount() > 0) {
        const DocNode& active = g.getNode(centerIdx);
        sf::Color cCol = categoryColor(active.category);
        sf::Color cBg = categoryBgColor(active.category);
        float cpw = drawPill(active.category, rightX + 16.0f, ry + 14.0f, 22.0f, cBg, cBg, cCol, 11, 9.0f, true);
        MyString metaYrSrc = fmtInt(active.year) + MyString("  |  ") + active.source;
        float metaMaxW = maxF(60.0f, rightW - (38.0f + cpw));
        drawText(fitTextToWidth(metaYrSrc, 11, metaMaxW, false, false),
                 rightX + 24.0f + cpw, ry + 18.0f, 11, COL_MUTED, false, false);

        MyString tw = wrapText(active.title, 15, rightW - 34.0f, 2, true);
        DynamicArray<MyString> tLines(3);
        splitLines(tw, tLines);
        for (int i = 0; i < tLines.size(); ++i) {
            drawText(tLines[i], rightX + 16.0f, ry + 46.0f + static_cast<float>(i) * 21.0f, 15, COL_INK, false, true);
        }
        drawText(fitTextToWidth(MyString("By ") + active.author, 12, rightW - 32.0f, false, false),
                 rightX + 16.0f, ry + 94.0f, 12, COL_MUTED, false, false);

        // Two Action Buttons: Read Article -> | Ask About Topic ->
        float btnGap = 10.0f;
        float btnW = (rightW - 32.0f - btnGap) * 0.5f;
        float btnY = ry + activeH - 46.0f;
        graphReadBtnRect = ClickRect(rightX + 16.0f, btnY, btnW, 34.0f);
        graphAskBtnRect = ClickRect(rightX + 16.0f + btnW + btnGap, btnY, btnW, 34.0f);

        bool readHov = graphReadBtnRect.contains(mx, my);
        drawRoundedRect(graphReadBtnRect.x, btnY, btnW, 34.0f, 9.0f,
                        readHov ? sf::Color(206, 66, 39) : COL_CORAL, COL_CORAL, 0.0f);
        MyString rLbl("Read Article ->");
        float rw = measureText(rLbl, 12, false, true);
        drawText(rLbl, graphReadBtnRect.x + (btnW - rw) * 0.5f, btnY + 9.0f, 12, COL_WHITE, false, true);

        bool askHov = graphAskBtnRect.contains(mx, my);
        drawRoundedRect(graphAskBtnRect.x, btnY, btnW, 34.0f, 9.0f,
                        askHov ? COL_CORAL_BG : COL_ALT,
                        askHov ? COL_CORAL : COL_BORDER, 1.0f);
        MyString aLbl("Ask About Topic ->");
        float aw = measureText(aLbl, 12, false, true);
        drawText(aLbl, graphAskBtnRect.x + (btnW - aw) * 0.5f, btnY + 9.0f, 12,
                 askHov ? COL_CORAL : COL_INK, false, true);
    }
    ry += activeH + 14.0f;

    // 2. Dijkstra Shortest Path Card (MinHeap)
    const DynamicArray<int>& trail = app.getDijkstraTrail();
    float dijkH = 166.0f;
    drawElevatedCard(rightX, ry, rightW, dijkH, 14.0f, COL_WHITE, COL_BORDER, 1.0f);
    MyString dijkHeading("Dijkstra Shortest Path");
    drawText(dijkHeading, rightX + 16.0f, ry + 14.0f, 14, COL_INK, false, true);
    MyString distStr = MyString("Cost: ") + fmtDouble(app.getLastDijkstraDist(), 1);
    float dsw = measureText(distStr, 11, true, true);
    float costX = rightX + rightW - dsw - 16.0f;
    drawText(distStr, costX, ry + 16.0f, 11, COL_AMBER, true, true);
    float minHeapX = rightX + 16.0f + measureText(dijkHeading, 14, false, true) + 8.0f;
    float minHeapW = measureText(MyString("MinHeap"), 10, false, true) + 16.0f;
    if (minHeapX + minHeapW + 8.0f <= costX) {
        drawPill(MyString("MinHeap"), minHeapX, ry + 12.0f, 22.0f, COL_AMBER_BG,
                 sf::Color(238, 206, 142), COL_AMBER, 10, 8.0f, true);
    }

    float dy = ry + 44.0f;
    if (trail.isEmpty()) {
        MyString prompt = wrapText(MyString("Right-click any graph node to compute shortest concept path."),
                                   12, rightW - 32.0f, 2);
        DynamicArray<MyString> pLines(3);
        splitLines(prompt, pLines);
        for (int i = 0; i < pLines.size(); ++i) {
            drawText(pLines[i], rightX + 16.0f, dy + 8.0f + static_cast<float>(i) * 18.0f, 12, COL_MUTED, false, false);
        }
    } else {
        int totalSteps = trail.size();
        int shownCount = totalSteps < 4 ? totalSteps : 4;
        for (int row = 0; row < shownCount; ++row) {
            // If path has >4 hops, show steps 1, 2, 3 and the final destination step
            int idx = (totalSteps > 4 && row == 3) ? (totalSteps - 1) : row;
            int id = trail[idx];
            if (id < 0 || id >= g.getNodeCount()) continue;
            ClickRect sr(rightX + 14.0f, dy, rightW - 28.0f, 25.0f);
            dijkstraStepRects.pushBack(sr);
            dijkstraStepIds.pushBack(id);
            bool hov = sr.contains(mx, my);
            drawRoundedRect(sr.x, sr.y, sr.w, 24.0f, 7.0f,
                            hov ? COL_AMBER_BG : COL_ALT,
                            hov ? COL_AMBER : COL_BORDER, 1.0f);
            MyString stepNum = fmtInt(idx + 1);
            drawText(stepNum, sr.x + 9.0f, sr.y + 4.0f, 11, COL_AMBER, true, true);
            bool isEndpoint = (idx == 0 || idx == totalSteps - 1);
            drawText(fitTextToWidth(g.getNode(id).title, 12, sr.w - 38.0f, false, isEndpoint),
                     sr.x + 28.0f, sr.y + 4.0f, 12, COL_INK, false, isEndpoint);
            dy += 28.0f;
        }
    }
    ry += dijkH + 14.0f;

    // 3. BFS Related Articles Card (Queue)
    float bfsH = maxF(140.0f, topY + bodyH - ry);
    drawElevatedCard(rightX, ry, rightW, bfsH, 14.0f, COL_WHITE, COL_BORDER, 1.0f);
    MyString bfsHeading("BFS Related Articles");
    drawText(bfsHeading, rightX + 16.0f, ry + 14.0f, 14, COL_INK, false, true);
    float qPillX = rightX + 16.0f + measureText(bfsHeading, 14, false, true) + 8.0f;
    float qPillW = measureText(MyString("Queue + HeapSort"), 10, false, true) + 16.0f;
    if (qPillX + qPillW + 14.0f <= rightX + rightW) {
        drawPill(MyString("Queue + HeapSort"), qPillX, ry + 12.0f, 22.0f, COL_EMERALD_BG,
                 sf::Color(178, 230, 203), COL_EMERALD, 10, 8.0f, true);
    }

    float listY = ry + 44.0f;
    float listH = maxF(40.0f, bfsH - 54.0f);
    graphListViewRect = ClickRect(rightX + 6.0f, listY, rightW - 12.0f, listH);

    sf::View prevView = pushViewport(window, winW, winH, graphListViewRect.x, graphListViewRect.y,
                                     graphListViewRect.w, graphListViewRect.h);
    float by = listY + 2.0f - graphListScrollY;
    float startY = by;
    const DynamicArray<GraphRec>& recs = app.getGraphRecommendations();

    for (int i = 0; i < recs.size(); ++i) {
        const GraphRec& rec = recs[i];
        float itemH = 54.0f;
        ClickRect r(rightX + 14.0f, by, rightW - 30.0f, itemH);
        graphRecRects.pushBack(r);
        graphRecIds.pushBack(rec.docIdx);
        bool hov = graphListViewRect.contains(mx, my) && r.contains(mx, my);
        drawRoundedRect(r.x, r.y, r.w, itemH, 9.0f,
                        hov ? COL_CORAL_BG : COL_WHITE,
                        hov ? COL_CORAL : COL_BORDER, 1.0f);

        sf::CircleShape dot(3.8f);
        dot.setOrigin({3.8f, 3.8f});
        dot.setPosition({r.x + 12.0f, r.y + 18.0f});
        dot.setFillColor(categoryColor(rec.category));
        window.draw(dot);

        MyString hopStr = MyString("Hop ") + fmtInt(rec.hops);
        float hw = measureText(hopStr, 10, false, true) + 14.0f;
        drawPill(hopStr, r.x + r.w - hw - 8.0f, r.y + 8.0f, 19.0f, COL_ALT, COL_BORDER, COL_MUTED, 10, 7.0f, true);
        float titleMaxW = maxF(48.0f, r.w - hw - 38.0f);
        drawText(fitTextToWidth(rec.title, 12, titleMaxW, false, true), r.x + 22.0f, r.y + 9.0f, 12, COL_INK, false, true);

        MyString via = rec.viaTopics.isEmpty() ? rec.category : (MyString("via: ") + rec.viaTopics);
        drawText(fitTextToWidth(via, 11, r.w - 32.0f, false, false), r.x + 22.0f, r.y + 31.0f, 11, COL_MUTED, false, false);
        by += itemH + 8.0f;
    }

    graphListContentH = maxF(0.0f, (by - startY) - listH + 12.0f);
    graphListScrollY = clampF(graphListScrollY, 0.0f, graphListContentH);
    if (graphListContentH > 4.0f) {
        float barH = maxF(24.0f, listH * (listH / (listH + graphListContentH)));
        float barY = listY + (graphListScrollY / graphListContentH) * (listH - barH);
        drawRoundedRect(rightX + rightW - 11.0f, barY, 4.0f, barH, 2.0f, sf::Color(200, 195, 185), sf::Color::Transparent, 0.0f);
    }
    window.setView(prevView);
}

// ============================================================================
// Interaction, Events & Render Loop
// ============================================================================

void GUIManager::handleClick(float mx, float my, bool rightClick) {
    // 1. Top Bar always active
    if (!rightClick && my <= 56.0f) {
        if (logoRect.contains(mx, my)) {
            forceHeroView = true;
            readerExplicitlyOpened = false;
            activeTab = 0;
            drawerMode = 0;
            inputBuffer.clear();
            suggestions.clear();
            inputFocused = true;
            return;
        }
        for (int t = 0; t < 2; ++t) {
            if (tabRects[t].contains(mx, my)) {
                activeTab = t;
                drawerMode = 0;
                if (activeTab == 1 && app.getGraphRecommendations().isEmpty() && app.getGraph().getNodeCount() > 0) {
                    int target = app.getActiveGraphDocIdx();
                    if (target < 0 || target >= app.getGraph().getNodeCount()) target = 0;
                    app.jumpToGraphNode(target);
                }
                return;
            }
        }
        if (libraryBtnRect.contains(mx, my)) {
            drawerMode = (drawerMode == 1) ? 0 : 1;
            drawerScrollY = 0.0f;
            return;
        }
        if (historyBtnRect.contains(mx, my)) {
            drawerMode = (drawerMode == 2) ? 0 : 2;
            drawerScrollY = 0.0f;
            return;
        }
        if (reloadBtnRect.contains(mx, my)) {
            app.reloadCorpus();
            populateCategoryOptions();
            syncCategoryIdxFromApp();
            toastMessage = MyString("Indexed ") + fmtInt(app.getStats().totalDocs)
                         + MyString(" docs in ") + fmtDouble(app.getLastReloadMs(), 1) + MyString(" ms");
            toastTimer = 4.0f;
            return;
        }
        return;
    }

    // 2. Overlay Side Drawer intercepts clicks when open
    if (drawerMode != 0) {
        if (rightClick) return;
        if (drawerCloseRect.contains(mx, my) || !drawerPanelRect.contains(mx, my)) {
            drawerMode = 0;
            return;
        }
        if (drawerViewRect.contains(mx, my)) {
            for (int i = 0; i < drawerItemRects.size(); ++i) {
                if (drawerItemRects[i].contains(mx, my)) {
                    if (drawerMode == 1) {
                        app.openDocument(drawerDocIds[i], -1);
                        forceHeroView = false;
                        readerExplicitlyOpened = true;
                        activeTab = 0;
                        drawerMode = 0;
                        readerScrollY = 0.0f;
                    } else if (drawerMode == 2) {
                        const DynamicArray<QueryHistoryItem>& hist = app.getQueryHistory();
                        int idx = drawerDocIds[i];
                        if (idx >= 0 && idx < hist.size()) {
                            app.replayHistory(hist[idx]);
                            syncCategoryIdxFromApp();
                            inputBuffer = hist[idx].query;
                            forceHeroView = false;
                            readerExplicitlyOpened = false;
                            activeTab = 0;
                            drawerMode = 0;
                            feedScrollY = 0.0f;
                            readerScrollY = 0.0f;
                        }
                    }
                    return;
                }
            }
        }
        return;
    }

    // 3. Tab 0 — Search (Hero or Answer View)
    if (activeTab == 0) {
        if (rightClick) return;
        for (int i = 0; i < suggRects.size(); ++i) {
            if (suggRects[i].contains(mx, my)) {
                applySuggestion(i);
                inputFocused = true;
                return;
            }
        }
        if (searchBtnRect.contains(mx, my)) {
            MyString q = inputBuffer.isEmpty() ? app.getCurrentQuery() : inputBuffer;
            MyString cat = (categoryIdx >= 0 && categoryIdx < categoryOptions.size())
                           ? categoryOptions[categoryIdx] : MyString("All");
            runSearch(q, cat);
            return;
        }
        if (inputRect.contains(mx, my)) {
            inputFocused = true;
            if (inputBuffer.isEmpty() && !forceHeroView && !app.getCurrentQuery().isEmpty()) {
                inputBuffer = app.getCurrentQuery();
            }
            return;
        }
        inputFocused = false;

        if (isHeroMode()) {
            for (int i = 0; i < heroCatRects.size(); ++i) {
                if (heroCatRects[i].contains(mx, my)) { categoryIdx = i; return; }
            }
            const DynamicArray<PresetQuery>& presets = app.getPresets();
            for (int i = 0; i < presetRects.size() && i < presets.size(); ++i) {
                if (presetRects[i].contains(mx, my)) {
                    runSearch(presets[i].query, presets[i].categoryFilter);
                    return;
                }
            }
            return;
        }

        // Answer State Controls
        if (backBtnRect.contains(mx, my) && app.getHistoryCount() > 0) {
            if (app.goBack()) {
                syncCategoryIdxFromApp();
                inputBuffer = app.getCurrentQuery();
                feedScrollY = 0.0f;
            }
            return;
        }
        if (catBtnRect.contains(mx, my) && categoryOptions.size() > 0) {
            categoryIdx = (categoryIdx + 1) % categoryOptions.size();
            if (!app.getCurrentQuery().isEmpty()) {
                runSearch(app.getCurrentQuery(), categoryOptions[categoryIdx]);
            }
            return;
        }
        if (feedViewRect.contains(mx, my)) {
            if (traceToggleRect.contains(mx, my)) { traceExpanded = !traceExpanded; return; }
            if (voiceBtnRect.contains(mx, my)) {
                if (app.isSpeaking()) app.stopSpeaking();
                else app.speakAnswer();
                return;
            }
            if (exploreGraphBtnRect.contains(mx, my)) {
                activeTab = 1;
                if (app.getGraphRecommendations().isEmpty() && app.getGraph().getNodeCount() > 0) {
                    int target = app.getActiveGraphDocIdx();
                    if (target < 0 || target >= app.getGraph().getNodeCount()) target = 0;
                    app.jumpToGraphNode(target);
                }
                return;
            }
            for (int i = 0; i < sourceCardRects.size(); ++i) {
                if (sourceCardRects[i].contains(mx, my)) {
                    app.selectCitation(i);
                    return;
                }
            }
            for (int i = 0; i < relatedChipRects.size() && i < relatedChipQueries.size(); ++i) {
                if (relatedChipRects[i].contains(mx, my)) {
                    runSearch(relatedChipQueries[i], MyString("All"));
                    return;
                }
            }
        }
        return;
    }

    // 4. Tab 1 — Knowledge Graph
    if (activeTab == 1) {
        for (int i = 0; i < graphNodeRects.size() && i < graphNodeIds.size(); ++i) {
            if (graphNodeRects[i].contains(mx, my)) {
                if (rightClick) app.setCustomGraphTarget(graphNodeIds[i]);
                else app.jumpToGraphNode(graphNodeIds[i]);
                return;
            }
        }
        if (rightClick) return;
        if (graphReadBtnRect.contains(mx, my)) {
            int activeId = app.getActiveGraphDocIdx();
            if (activeId >= 0) {
                app.openDocument(activeId, -1);
                forceHeroView = false;
                readerExplicitlyOpened = true;
                activeTab = 0;
                readerScrollY = 0.0f;
            }
            return;
        }
        if (graphAskBtnRect.contains(mx, my)) {
            int activeId = app.getActiveGraphDocIdx();
            if (activeId >= 0 && activeId < app.getGraph().getNodeCount()) {
                runSearch(app.getGraph().getNode(activeId).title, MyString("All"));
            }
            return;
        }
        for (int i = 0; i < dijkstraStepRects.size() && i < dijkstraStepIds.size(); ++i) {
            if (dijkstraStepRects[i].contains(mx, my)) {
                app.jumpToGraphNode(dijkstraStepIds[i]);
                return;
            }
        }
        if (graphListViewRect.contains(mx, my)) {
            for (int i = 0; i < graphRecRects.size() && i < graphRecIds.size(); ++i) {
                if (graphRecRects[i].contains(mx, my)) {
                    app.jumpToGraphNode(graphRecIds[i]);
                    return;
                }
            }
        }
    }
}

void GUIManager::handleEvents() {
    while (const auto ev = window.pollEvent()) {
        if (ev->is<sf::Event::Closed>()) {
            window.close();
        } else if (const auto* resized = ev->getIf<sf::Event::Resized>()) {
            winW = resized->size.x < 960u ? 960u : resized->size.x;
            winH = resized->size.y < 640u ? 640u : resized->size.y;
            window.setView(sf::View(sf::FloatRect({0.0f, 0.0f}, {static_cast<float>(winW), static_cast<float>(winH)})));
        } else if (const auto* mb = ev->getIf<sf::Event::MouseButtonPressed>()) {
            sf::Vector2f worldPos = window.mapPixelToCoords(mb->position);
            bool right = (mb->button == sf::Mouse::Button::Right);
            if (mb->button == sf::Mouse::Button::Left || right) handleClick(worldPos.x, worldPos.y, right);
        } else if (const auto* wh = ev->getIf<sf::Event::MouseWheelScrolled>()) {
            sf::Vector2f worldPos = window.mapPixelToCoords(wh->position);
            float mx = worldPos.x;
            float my = worldPos.y;
            float delta = -wh->delta * 44.0f;
            if (drawerMode != 0) {
                if (drawerViewRect.contains(mx, my)) {
                    drawerScrollY = clampF(drawerScrollY + delta, 0.0f, drawerContentH);
                }
            } else if (activeTab == 0 && !isHeroMode()) {
                if (readerViewRect.contains(mx, my)) {
                    readerScrollY = clampF(readerScrollY + delta, 0.0f, readerContentH);
                } else if (feedViewRect.contains(mx, my)) {
                    feedScrollY = clampF(feedScrollY + delta, 0.0f, feedContentH);
                }
            } else if (activeTab == 1 && graphListViewRect.contains(mx, my)) {
                graphListScrollY = clampF(graphListScrollY + delta, 0.0f, graphListContentH);
            }
        } else if (const auto* kp = ev->getIf<sf::Event::KeyPressed>()) {
            if (kp->code == sf::Keyboard::Key::Escape) {
                if (drawerMode != 0) drawerMode = 0;
                else suggestions.clear();
            } else if (kp->control && kp->code == sf::Keyboard::Key::V &&
                       activeTab == 0 && drawerMode == 0 && inputFocused) {
                sf::String clip = sf::Clipboard::getString();
                std::size_t n = clip.getSize();
                for (std::size_t i = 0; i < n && inputBuffer.length() < 140; ++i) {
                    char32_t cp = clip[i];
                    if (cp >= 32u && cp < 127u) {
                        inputBuffer.pushBack(static_cast<char>(cp));
                    }
                }
                app.getAutocomplete(inputBuffer, suggestions, autocompleteWord);
            } else if (kp->code == sf::Keyboard::Key::Enter && activeTab == 0 && drawerMode == 0 && inputFocused) {
                MyString q = inputBuffer.isEmpty() ? app.getCurrentQuery() : inputBuffer;
                MyString cat = (categoryIdx >= 0 && categoryIdx < categoryOptions.size())
                               ? categoryOptions[categoryIdx] : MyString("All");
                runSearch(q, cat);
            } else if (kp->code == sf::Keyboard::Key::Tab && activeTab == 0 && drawerMode == 0 && inputFocused) {
                if (!suggestions.isEmpty()) applySuggestion(0);
            }
        } else if (const auto* txt = ev->getIf<sf::Event::TextEntered>()) {
            if (activeTab == 0 && drawerMode == 0 && inputFocused) {
                char32_t cp = txt->unicode;
                if (cp == 8u) {
                    if (!inputBuffer.isEmpty()) {
                        inputBuffer.popBack();
                        app.getAutocomplete(inputBuffer, suggestions, autocompleteWord);
                    }
                } else if (cp >= 32u && cp < 127u && inputBuffer.length() < 140) {
                    inputBuffer.pushBack(static_cast<char>(cp));
                    app.getAutocomplete(inputBuffer, suggestions, autocompleteWord);
                }
            }
        }
    }
}

void GUIManager::renderFrame() {
    window.clear(COL_BG);
    drawDotGrid(0.0f, 56.0f, static_cast<float>(winW), static_cast<float>(winH - 56u));

    sf::Vector2f worldMp = window.mapPixelToCoords(sf::Mouse::getPosition(window));
    float mx = worldMp.x;
    float my = worldMp.y;
    float bgMx = (drawerMode != 0) ? -1.0f : mx;
    float bgMy = (drawerMode != 0) ? -1.0f : my;

    if (activeTab == 0) {
        if (isHeroMode()) drawHeroView(bgMx, bgMy);
        else drawAnswerView(bgMx, bgMy);
    } else {
        drawGraphTab(bgMx, bgMy);
    }

    drawTopBar(mx, my);
    drawOverlayDrawer(mx, my);
    drawToast();
    window.display();
}

void GUIManager::run() {
    sf::Clock clock;
    while (window.isOpen()) {
        float dt = clock.restart().asSeconds();
        caretTimer += dt;
        if (toastTimer > 0.0f) {
            toastTimer -= dt;
            if (toastTimer < 0.0f) toastTimer = 0.0f;
        }
        app.update();
        handleEvents();
        renderFrame();
    }
}

bool GUIManager::captureScreenshot(const MyString& outputPath) {
    if (!window.isOpen()) return false;
    populateCategoryOptions();
    syncCategoryIdxFromApp();
    drawerMode = 0;
    readerExplicitlyOpened = false;
    forceHeroView = app.getCurrentQuery().isEmpty();
    inputFocused = forceHeroView;
    suggestions.clear();
    if (!forceHeroView && inputBuffer.isEmpty()) {
        inputBuffer = app.getCurrentQuery();
    }
    feedScrollY = 0.0f;
    renderFrame();
    renderFrame();

    sf::Texture tex({winW, winH});
    tex.update(window);
    return tex.copyToImage().saveToFile(outputPath.c_str());
}

void GUIManager::setActiveTab(int tabIdx) {
    activeTab = (tabIdx == 1) ? 1 : 0;
    drawerMode = 0;
}
