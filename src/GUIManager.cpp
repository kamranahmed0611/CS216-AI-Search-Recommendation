#include "GUIManager.h"
#include <cmath>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace {

int countLines(const MyString& s) {
    int lines = 1;
    for (int i = 0; i < s.length(); ++i) {
        if (s[i] == '\n') ++lines;
    }
    return lines;
}

float snapPx(float v) {
    return std::floor(v + 0.5f);
}

float clampF(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

float minF(float a, float b) {
    return (a < b) ? a : b;
}

float maxF(float a, float b) {
    return (a > b) ? a : b;
}

float absF(float v) {
    return (v < 0.0f) ? -v : v;
}

sf::Color lerpColor(sf::Color a, sf::Color b, float t) {
    t = clampF(t, 0.0f, 1.0f);
    unsigned char r = static_cast<unsigned char>(a.r + (b.r - a.r) * t + 0.5f);
    unsigned char g = static_cast<unsigned char>(a.g + (b.g - a.g) * t + 0.5f);
    unsigned char bl = static_cast<unsigned char>(a.b + (b.b - a.b) * t + 0.5f);
    unsigned char al = static_cast<unsigned char>(a.a + (b.a - a.a) * t + 0.5f);
    return sf::Color(r, g, bl, al);
}

MyString fmtInt(int v) {
    char buf[32];
    myIntToStr(v, buf, 32);
    return MyString(buf);
}

MyString fmtDouble(double v, int dec) {
    char buf[48];
    myDoubleToStr(v, dec, buf, 48);
    return MyString(buf);
}

MyString fmtChar(char c) {
    char buf[2] = { c, '\0' };
    return MyString(buf);
}

MyString truncateWithEllipsis(const MyString& s, int maxLen) {
    if (s.length() <= maxLen || maxLen < 4) return s;
    MyString out = s.substr(0, maxLen - 3);
    out.append("...");
    return out;
}

MyString firstTopicWord(const MyString& topics) {
    if (topics.isEmpty()) return MyString("");
    int comma = topics.find(",");
    MyString tok = (comma > 0) ? topics.substr(0, comma).trim() : topics.trim();
    return truncateWithEllipsis(tok, 14);
}

ClickRect clipClickRect(const ClickRect& r, float minY, float maxY) {
    float top = maxF(r.y, minY);
    float bot = minF(r.y + r.h, maxY);
    if (bot <= top) return ClickRect(0.0f, 0.0f, 0.0f, 0.0f);
    return ClickRect(r.x, top, r.w, bot - top);
}

// Configures a hardware-clipped SFML sub-viewport for scrollable lists/drawers
// while maintaining 1:1 pixel mapping so glyphs stay sharp and un-stretched.
sf::View pushClippedViewport(sf::RenderWindow& win, unsigned int winW, unsigned int winH,
                             float x, float y, float w, float h) {
    sf::View prev = win.getView();
    sf::View v(sf::FloatRect({x, y}, {w, h}));
    v.setViewport(sf::FloatRect(
        {x / static_cast<float>(winW), y / static_cast<float>(winH)},
        {w / static_cast<float>(winW), h / static_cast<float>(winH)}
    ));
    win.setView(v);
    return prev;
}

} // namespace

// Requests Per-Monitor V2 DPI awareness on Windows so OS bitmap scaling does
// not blur SFML text and rounded vectors on high-DPI laptop displays.
void GUIManager::enableWindowsDpiAwareness() {
    HMODULE user32 = LoadLibraryA("user32.dll");
    if (user32) {
        typedef BOOL(WINAPI* SetDpiCtxFn)(void*);
        SetDpiCtxFn fn = reinterpret_cast<SetDpiCtxFn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"))
        );
        if (fn) {
            if (fn(reinterpret_cast<void*>(static_cast<long long>(-4)))) {
                FreeLibrary(user32);
                return;
            }
        }
        FreeLibrary(user32);
    }
    SetProcessDPIAware();
}

GUIManager::GUIManager(AppController& controller)
    : winW(1440),
      winH(900),
      fontLoaded(false),
      monoLoaded(false),
      app(controller),
      activeView(0),
      darkTheme(true),
      heroMode(true),
      drawerOpen(false),
      drawerTab(0),
      traceExpanded(true),
      showAllRawResults(false),
      briefTeamMenuOpen(false),
      uiScale(1.0f),
      geminiAnim(controller.isGeminiEnabled() ? 1.0f : 0.0f),
      inputBuffer(""),
      selectedTeamMode("AUTO"),
      searchFocused(true),
      teamMenuOpen(false),
      suggestions(8),
      autocompleteToken(""),
      hoveredSuggestion(-1),
      mainScrollY(0.0f),
      mainContentH(0.0f),
      briefScrollY(0.0f),
      briefContentH(0.0f),
      drawerScrollY(0.0f),
      drawerContentH(0.0f),
      historyScrollY(0.0f),
      historyContentH(0.0f),
      toastMessage(""),
      toastTimer(0.0f),
      caretTimer(0.0f),
      loadedRawMeetingId(""),
      fullMeetingTurns(128),
      lastCenteredTurnId(-1),
      dotGridVerts(sf::PrimitiveType::Points),
      dotGridBuiltForDark(true),
      dotGridBuiltW(0),
      dotGridBuiltH(0),
      dotGridBuiltScale(1.0f),
      bentoCardRects(6),
      extraPresetRects(10),
      citationPillRects(12),
      rawResultCardRects(24),
      briefTeamRects(40),
      briefEvidenceRects(24),
      graphExplorerNodeRects(24),
      graphExplorerNodeIds(24),
      graphSidebarRecRects(16),
      graphSidebarRecIds(16),
      graphMeetingChipRects(16),
      graphMeetingChipIds(16),
      hoveredGraphNodeIdx(-1),
      histRowRects(80),
      cachedHistoryRecords(80),
      drawerHitChipRects(12),
      teamOptionRects(48),
      teamOptions(48),
      suggestionRects(8) {
    populateTeamOptions();
}

void GUIManager::populateTeamOptions() {
    teamOptions.clear();
    teamOptions.pushBack(MyString("AUTO"));
    teamOptions.pushBack(MyString("ALL"));
    const DynamicArray<MyString>& corpusTeams = app.getTeams();
    for (int i = 0; i < corpusTeams.size(); ++i) {
        if (!teamOptions.contains(corpusTeams[i])) {
            teamOptions.pushBack(corpusTeams[i]);
        }
    }
}

ThemePalette GUIManager::getPalette() const {
    ThemePalette p;
    if (darkTheme) {
        // Dark Studio Palette (#131314 canvas, #1E1F20 surface, #282A2C elevated)
        p.bg           = sf::Color(19, 19, 20);
        p.dotGrid      = sf::Color(48, 49, 52);
        p.surface      = sf::Color(30, 31, 32);
        p.surfaceAlt   = sf::Color(40, 42, 44);
        p.drawerBg     = sf::Color(27, 27, 29);
        p.border       = sf::Color(51, 53, 56);
        p.borderStrong = sf::Color(68, 71, 70);
        p.text         = sf::Color(227, 227, 227);
        p.muted        = sf::Color(142, 145, 143);
        p.coral        = sf::Color(255, 107, 74);
        p.coralBg      = sf::Color(58, 32, 27);
        p.blue         = sf::Color(138, 180, 248);
        p.blueBg       = sf::Color(34, 45, 62);
        p.green        = sf::Color(129, 201, 149);
        p.greenBg      = sf::Color(28, 52, 36);
        p.amber        = sf::Color(253, 214, 99);
        p.amberBg      = sf::Color(58, 49, 26);
        p.red          = sf::Color(242, 139, 130);
        p.redBg        = sf::Color(62, 30, 30);
    } else {
        // Warm Paper Light Palette (#F5EFE6 canvas, #FFFFFF surface, #0A0F1D ink)
        p.bg           = sf::Color(245, 239, 230);
        p.dotGrid      = sf::Color(198, 188, 173);
        p.surface      = sf::Color(255, 255, 255);
        p.surfaceAlt   = sf::Color(237, 229, 216);
        p.drawerBg     = sf::Color(250, 246, 240);
        p.border       = sf::Color(216, 207, 191);
        p.borderStrong = sf::Color(191, 174, 160);
        p.text         = sf::Color(10, 15, 29);
        p.muted        = sf::Color(75, 85, 99);
        p.coral        = sf::Color(230, 61, 23);
        p.coralBg      = sf::Color(252, 232, 227);
        p.blue         = sf::Color(26, 115, 232);
        p.blueBg       = sf::Color(232, 240, 254);
        p.green        = sf::Color(4, 120, 87);
        p.greenBg      = sf::Color(220, 245, 236);
        p.amber        = sf::Color(180, 83, 9);
        p.amberBg      = sf::Color(254, 243, 199);
        p.red          = sf::Color(185, 28, 28);
        p.redBg        = sf::Color(254, 226, 226);
    }
    return p;
}

void GUIManager::rebuildDotGrid() {
    ThemePalette p = getPalette();
    int step = static_cast<int>(snapPx(s(28.0f)));
    if (step < 14) step = 14;
    int offset = step / 2;

    int cols = static_cast<int>(winW) / step + 2;
    int rows = static_cast<int>(winH) / step + 2;
    dotGridVerts.setPrimitiveType(sf::PrimitiveType::Points);
    dotGridVerts.resize(static_cast<unsigned long long>(cols * rows));
    int idx = 0;
    for (int y = offset; y < static_cast<int>(winH); y += step) {
        for (int x = offset; x < static_cast<int>(winW); x += step) {
            dotGridVerts[idx].position = {static_cast<float>(x), static_cast<float>(y)};
            dotGridVerts[idx].color = p.dotGrid;
            ++idx;
        }
    }
    dotGridVerts.resize(static_cast<unsigned long long>(idx));
    dotGridBuiltForDark = darkTheme;
    dotGridBuiltW = winW;
    dotGridBuiltH = winH;
    dotGridBuiltScale = uiScale;
}

bool GUIManager::initWindow(bool fixedScreenshotSize) {
    enableWindowsDpiAwareness();

    fontLoaded = uiFont.openFromFile("C:/Windows/Fonts/segoeui.ttf");
    if (!fontLoaded) fontLoaded = uiFont.openFromFile("C:/Windows/Fonts/arial.ttf");
    monoLoaded = monoFont.openFromFile("C:/Windows/Fonts/consola.ttf");
    if (!monoLoaded) {
        monoFont = uiFont;
        monoLoaded = fontLoaded;
    }
    if (!fontLoaded) return false;

    uiFont.setSmooth(false);
    monoFont.setSmooth(false);

    if (fixedScreenshotSize) {
        winW = 1440;
        winH = 900;
    } else {
        sf::Vector2u desk = sf::VideoMode::getDesktopMode().size;
        winW = (desk.x > 1500) ? 1440u : (desk.x > 1060 ? desk.x - 60u : 1024u);
        winH = (desk.y > 980)  ? 900u  : (desk.y > 760  ? desk.y - 80u : 720u);
    }

    sf::ContextSettings ctx;
    ctx.antiAliasingLevel = 8;

    window.create(
        sf::VideoMode({winW, winH}),
        "AI Search & Meeting Memory Engine (Zero-STL C++17 & SFML 3)",
        sf::Style::Default,
        sf::State::Windowed,
        ctx
    );
    window.setFramerateLimit(60);
    window.setKeyRepeatEnabled(true);
    window.requestFocus();

    if (!fixedScreenshotSize) {
        HWND hwnd = reinterpret_cast<HWND>(window.getNativeHandle());
        if (hwnd) {
            ShowWindow(hwnd, SW_SHOWNORMAL);
            SetForegroundWindow(hwnd);
        }
    }

    sf::View logicalView(sf::FloatRect(
        {0.0f, 0.0f},
        {static_cast<float>(winW), static_cast<float>(winH)}
    ));
    window.setView(logicalView);
    rebuildDotGrid();
    return true;
}

float GUIManager::getDrawerWidth() const {
    float raw = 468.0f;
    if (winW < 1160) raw = 380.0f;
    else if (winW < 1380) raw = 430.0f;
    float scaled = s(raw);
    float maxAllowed = static_cast<float>(winW) * 0.43f;
    return minF(scaled, maxAllowed);
}

float GUIManager::getMainAreaWidth() const {
    return drawerOpen ? (static_cast<float>(winW) - getDrawerWidth() - s(16.0f))
                      : static_cast<float>(winW);
}

float GUIManager::getDockY() const {
    return static_cast<float>(winH) - s(72.0f);
}

void GUIManager::adjustZoom(float delta) {
    float next = clampF(uiScale + delta, 0.80f, 1.35f);
    next = std::floor(next * 20.0f + 0.5f) / 20.0f;
    if (absF(next - uiScale) > 0.001f) {
        uiScale = next;
        rebuildDotGrid();
        toastMessage = MyString("Screen & Grid Zoom: ") + fmtInt(static_cast<int>(uiScale * 100.0f + 0.5f)) + MyString("%");
        toastTimer = 1.6f;
    }
}

void GUIManager::drawRoundedRect(float x, float y, float w, float h, float radius,
                                 sf::Color fill, sf::Color outline, float thickness) {
    if (w <= 0.0f || h <= 0.0f) return;
    float r = radius;
    if (r > w * 0.5f) r = w * 0.5f;
    if (r > h * 0.5f) r = h * 0.5f;
    if (r < 1.0f) r = 1.0f;

    const int segs = 7;
    sf::ConvexShape shape(static_cast<unsigned long long>(segs * 4));
    const double PI = 3.14159265358979323846;

    float sx = snapPx(x);
    float sy = snapPx(y);
    float sw = snapPx(w);
    float sh = snapPx(h);

    float cx[4] = { sx + sw - r, sx + sw - r, sx + r, sx + r };
    float cy[4] = { sy + r,      sy + sh - r, sy + sh - r, sy + r };
    double startAngles[4] = { -PI / 2.0, 0.0, PI / 2.0, PI };

    int ptIdx = 0;
    for (int corner = 0; corner < 4; ++corner) {
        for (int k = 0; k < segs; ++k) {
            double ang = startAngles[corner] +
                (PI / 2.0) * static_cast<double>(k) / static_cast<double>(segs - 1);
            float px = cx[corner] + r * static_cast<float>(std::cos(ang));
            float py = cy[corner] + r * static_cast<float>(std::sin(ang));
            shape.setPoint(static_cast<unsigned long long>(ptIdx++), {px, py});
        }
    }
    shape.setFillColor(fill);
    shape.setOutlineColor(outline);
    shape.setOutlineThickness(thickness);
    window.draw(shape);
}

void GUIManager::drawText(const MyString& str, float x, float y, unsigned int size,
                          sf::Color color, bool useMono, bool bold) {
    if (!fontLoaded || str.isEmpty()) return;
    const sf::Font& f = (useMono && monoLoaded) ? monoFont : uiFont;
    sf::Text txt(f, sf::String(str.c_str()), size);
    if (bold) txt.setStyle(sf::Text::Bold);
    txt.setPosition({snapPx(x), snapPx(y)});
    txt.setFillColor(color);
    window.draw(txt);
}

float GUIManager::measureTextWidth(const MyString& str, unsigned int size,
                                   bool useMono, bool bold) const {
    if (!fontLoaded || str.isEmpty()) return 0.0f;
    const sf::Font& f = (useMono && monoLoaded) ? monoFont : uiFont;
    sf::Text txt(f, sf::String(str.c_str()), size);
    if (bold) txt.setStyle(sf::Text::Bold);
    return txt.getLocalBounds().size.x;
}

void GUIManager::drawPill(const MyString& label, float x, float y, float h,
                          sf::Color bg, sf::Color outline, sf::Color fg,
                          unsigned int fontSize, float padX,
                          bool withDot, sf::Color dotCol) {
    float tw = measureTextWidth(label, fontSize);
    float dotSpace = withDot ? s(12.0f) : 0.0f;
    float w = tw + padX * 2.0f + dotSpace;
    drawRoundedRect(x, y, w, h, h * 0.5f, bg, outline, 1.0f);

    float tx = x + padX;
    if (withDot) {
        float dr = s(3.5f);
        sf::CircleShape dot(dr);
        dot.setFillColor(dotCol);
        dot.setPosition({snapPx(x + padX), snapPx(y + (h - dr * 2.0f) * 0.5f)});
        window.draw(dot);
        tx += s(12.0f);
    }
    float ty = y + (h - static_cast<float>(fontSize) * 1.25f) * 0.5f;
    drawText(label, tx, ty, fontSize, fg, false, false);
}

void GUIManager::drawCrispVectorLogo(float x, float y, float size) {
    ThemePalette p = getPalette();
    drawRoundedRect(x, y, size, size, size * 0.24f, p.surface, p.borderStrong, 1.1f);

    float x1 = x + size * 0.28f, y1 = y + size * 0.68f;
    float x2 = x + size * 0.50f, y2 = y + size * 0.28f;
    float x3 = x + size * 0.74f, y3 = y + size * 0.62f;

    sf::Vertex lines[6] = {
        {{x1, y1}, p.muted}, {{x2, y2}, p.muted},
        {{x2, y2}, p.muted}, {{x3, y3}, p.muted},
        {{x1, y1}, p.muted}, {{x3, y3}, p.muted}
    };
    window.draw(lines, 6, sf::PrimitiveType::Lines);

    float nr = size * 0.11f;
    sf::CircleShape c1(nr);
    c1.setFillColor(p.blue);
    c1.setPosition({x1 - nr, y1 - nr});
    window.draw(c1);

    sf::CircleShape c2(nr * 1.12f);
    c2.setFillColor(p.coral);
    c2.setPosition({x2 - nr * 1.12f, y2 - nr * 1.12f});
    window.draw(c2);

    sf::CircleShape c3(nr);
    c3.setFillColor(p.green);
    c3.setPosition({x3 - nr, y3 - nr});
    window.draw(c3);
}

MyString GUIManager::wrapTextManual(const MyString& text, const sf::Font& f,
                                    unsigned int charSize, float maxWidth,
                                    bool bold) const {
    if (text.isEmpty() || maxWidth < 36.0f) return text;

    MyString out;
    MyString line;
    MyString word;

    auto flushWord = [&]() {
        if (word.isEmpty()) return;
        MyString candidate = line.isEmpty() ? word : (line + MyString(" ") + word);
        sf::Text probe(f, sf::String(candidate.c_str()), charSize);
        if (bold) probe.setStyle(sf::Text::Bold);
        if (probe.getLocalBounds().size.x <= maxWidth) {
            line = candidate;
        } else {
            if (!line.isEmpty()) {
                out.append(line);
                out.pushBack('\n');
                line = word;
            } else {
                MyString chunk;
                for (int k = 0; k < word.length(); ++k) {
                    MyString nxt = chunk;
                    nxt.pushBack(word[k]);
                    sf::Text tp(f, sf::String(nxt.c_str()), charSize);
                    if (bold) tp.setStyle(sf::Text::Bold);
                    if (tp.getLocalBounds().size.x > maxWidth && !chunk.isEmpty()) {
                        out.append(chunk);
                        out.pushBack('\n');
                        chunk.clear();
                    }
                    chunk.pushBack(word[k]);
                }
                line = chunk;
            }
        }
        word.clear();
    };

    for (int i = 0; i < text.length(); ++i) {
        char c = text[i];
        if (c == '\r') continue;
        if (c == '\n') {
            flushWord();
            out.append(line);
            out.pushBack('\n');
            line.clear();
        } else if (c == ' ' || c == '\t') {
            flushWord();
        } else {
            word.pushBack(c);
        }
    }
    flushWord();
    if (!line.isEmpty()) out.append(line);
    return out;
}

void GUIManager::refreshDrawerTranscript(bool autoCenterOnMatch) {
    TurnNode* sel = app.getSelectedTurn();
    if (!sel) {
        loadedRawMeetingId.clear();
        fullMeetingTurns.clear();
        lastCenteredTurnId = -1;
        return;
    }

    bool meetingChanged = !loadedRawMeetingId.equals(sel->meetingId);
    if (meetingChanged) {
        loadedRawMeetingId = sel->meetingId;
        app.getFullMeetingTurns(loadedRawMeetingId, fullMeetingTurns);
    }

    if (autoCenterOnMatch && (meetingChanged || lastCenteredTurnId != sel->turnId)) {
        lastCenteredTurnId = sel->turnId;
        float drawW = getDrawerWidth();
        float textW = drawW - s(40.0f);
        const sf::Font& f = uiFont;
        unsigned int bodySz = fontPx(12);
        float bLH = static_cast<float>(bodySz) * 1.38f;
        float yAccum = s(4.0f);
        float targetY = 0.0f;

        for (int i = 0; i < fullMeetingTurns.size(); ++i) {
            TurnNode* t = fullMeetingTurns[i];
            if (t->turnId == sel->turnId) {
                targetY = yAccum;
                break;
            }
            MyString wrapped = wrapTextManual(t->text, f, bodySz, textW, false);
            int lines = countLines(wrapped);
            float rowH = s(24.0f) + static_cast<float>(lines) * bLH + s(8.0f);
            yAccum += rowH;
        }

        float viewH = maxF(120.0f, static_cast<float>(winH) - getTopBarH() - s(165.0f));
        drawerScrollY = maxF(0.0f, targetY - viewH * 0.25f);
    }
}

void GUIManager::triggerSearch(const MyString& query, const MyString& teamMode,
                               bool openDrawerAfter, bool asyncLlm) {
    MyString trimmed = query.trim();
    if (trimmed.isEmpty()) {
        toastMessage = "Type a question or choose a starter card.";
        toastTimer = 2.0f;
        return;
    }

    inputBuffer = trimmed;
    selectedTeamMode = teamMode;
    suggestions.clear();
    teamMenuOpen = false;
    briefTeamMenuOpen = false;
    hoveredSuggestion = -1;
    activeView = 0;
    heroMode = false;
    showAllRawResults = false;
    mainScrollY = 0.0f;
    lastCenteredTurnId = -1;

    app.executeSearch(trimmed, teamMode, true, asyncLlm);
    refreshDrawerTranscript(true);

    if (openDrawerAfter) {
        drawerOpen = true;
        drawerTab = 0;
    }
}

void GUIManager::applySuggestion(int idx) {
    if (idx < 0 || idx >= suggestions.size()) return;
    MyString chosen = suggestions[idx];

    int n = inputBuffer.length();
    int cut = n;
    while (cut > 0 && myIsAlphaNum(inputBuffer[cut - 1])) --cut;
    inputBuffer = inputBuffer.substr(0, cut);
    inputBuffer.append(chosen);
    inputBuffer.pushBack(' ');
    suggestions.clear();
    hoveredSuggestion = -1;
}

void GUIManager::drawTopNavBar(const ThemePalette& p, float mx, float my) {
    float barH = getTopBarH();
    float winWf = static_cast<float>(winW);

    // Semi-blended top chrome strip hosting mode switcher and system controls
    sf::RectangleShape barBg({winWf, barH});
    barBg.setPosition({0.0f, 0.0f});
    barBg.setFillColor(darkTheme ? sf::Color(19, 19, 20, 240) : sf::Color(245, 239, 230, 240));
    window.draw(barBg);

    sf::RectangleShape barLine({winWf, 1.0f});
    barLine.setPosition({0.0f, barH});
    barLine.setFillColor(p.border);
    window.draw(barLine);

    // 1. Minimal Brand Logo + Clean Name
    float padX = s(18.0f);
    float logoSz = s(26.0f);
    float logoY = (barH - logoSz) * 0.5f;
    drawCrispVectorLogo(padX, logoY, logoSz);

    unsigned int brandSz = fontPx(14);
    float brandX = padX + logoSz + s(10.0f);
    float brandW = measureTextWidth(MyString("AI SEARCH"), brandSz, false, true);
    drawText(MyString("AI SEARCH"), brandX, (barH - static_cast<float>(brandSz) * 1.25f) * 0.5f,
             brandSz, p.text, false, true);

    float brandRight = brandX + brandW;
    if (winWf >= s(1340.0f)) {
        MyString sub("MEETING MEMORY ENGINE");
        unsigned int subSz = fontPx(10);
        float subW = measureTextWidth(sub, subSz);
        drawText(sub, brandRight + s(10.0f), (barH - static_cast<float>(subSz) * 1.25f) * 0.5f,
                 subSz, p.muted);
        brandRight += s(10.0f) + subW;
    }
    logoHomeRect = ClickRect(padX - s(4.0f), logoY - s(4.0f), brandRight - padX + s(10.0f), logoSz + s(8.0f));

    // 2. Clean Minimal Mode Links (only active tab gets soft pill surface — zero border spam!)
    const char* tabLabels[4] = { "Search", "Pre-Brief", "Graph", "History" };
    unsigned int tabSz = fontPx(12);
    float tabH = s(30.0f);
    float tabY = (barH - tabH) * 0.5f;
    float tabGap = s(4.0f);

    float tabX = maxF(brandRight + s(20.0f), s(260.0f));
    for (int i = 0; i < 4; ++i) {
        MyString lbl(tabLabels[i]);
        float tw = measureTextWidth(lbl, tabSz, false, activeView == i);
        float w = tw + s(22.0f);
        ClickRect r(tabX, tabY, w, tabH);
        modeTabRects[i] = r;
        bool active = (activeView == i);
        bool hov = r.contains(mx, my);

        if (active || hov) {
            drawRoundedRect(r.x, r.y, r.w, r.h, tabH * 0.5f,
                            active ? p.surfaceAlt : p.surface,
                            active ? p.borderStrong : sf::Color::Transparent, 1.0f);
        }
        drawText(lbl, r.x + s(11.0f), r.y + (tabH - static_cast<float>(tabSz) * 1.25f) * 0.5f,
                 tabSz, active ? p.text : (hov ? p.text : p.muted), false, active);
        tabX += w + tabGap;
    }

    // Right control cluster: Zoom, Gemini switch, Quarantine, Theme, Evidence Canvas
    float rx = winWf - s(18.0f);
    float pillH = s(30.0f);
    float pillY = (barH - pillH) * 0.5f;
    unsigned int ctrlSz = fontPx(11);
    float gap = s(8.0f);

    // 3a. Evidence Canvas Pill
    MyString cLbl = drawerOpen ? MyString("Close Canvas") : MyString("Evidence Canvas");
    float cW = measureTextWidth(cLbl, ctrlSz) + s(24.0f);
    rx -= cW;
    canvasPillRect = ClickRect(rx, pillY, cW, pillH);
    drawPill(cLbl, rx, pillY, pillH,
             drawerOpen ? p.surfaceAlt : p.surface,
             drawerOpen ? p.coral : p.border,
             p.text, ctrlSz, s(12.0f));

    // 3b. Theme Pill
    rx -= gap;
    MyString tLbl = darkTheme ? MyString("Light") : MyString("Dark");
    float tW = measureTextWidth(tLbl, ctrlSz) + s(34.0f);
    rx -= tW;
    themePillRect = ClickRect(rx, pillY, tW, pillH);
    drawPill(tLbl, rx, pillY, pillH, p.surface, p.border, p.text, ctrlSz, s(11.0f), true, p.amber);

    // 3c. Quarantine Pill (quiet surface pill + amber/red dot)
    rx -= gap;
    bool quar = app.isQuarantineEnabled();
    MyString qLbl = quar ? MyString("Quarantine") : MyString("Unblocked");
    float qW = measureTextWidth(qLbl, ctrlSz) + s(32.0f);
    rx -= qW;
    quarantinePillRect = ClickRect(rx, pillY, qW, pillH);
    drawPill(qLbl, rx, pillY, pillH, p.surface, p.border, quar ? p.text : p.red,
             ctrlSz, s(11.0f), true, quar ? p.amber : p.red);

    // 3d. Smoothly interpolated 60-FPS Gemini sliding toggle switch
    rx -= gap;
    bool gemPending = app.isSummaryPending() || app.isBriefPending();
    MyString gLbl = gemPending ? MyString("Syncing...")
                               : (app.isGeminiEnabled() ? MyString("Gemini ON") : MyString("Gemini OFF"));
    float trackW = s(32.0f);
    float trackH = s(16.0f);
    float gTextW = measureTextWidth(MyString("Gemini OFF"), ctrlSz);
    float gW = trackW + s(8.0f) + gTextW + s(18.0f);
    rx -= gW;
    geminiSwitchRect = ClickRect(rx, pillY, gW, pillH);

    sf::Color swOut = lerpColor(p.border, p.green, geminiAnim * 0.55f);
    drawRoundedRect(rx, pillY, gW, pillH, pillH * 0.5f, p.surface, swOut, 1.0f);

    float tx = rx + s(7.0f);
    float ty = pillY + (pillH - trackH) * 0.5f;
    sf::Color trackFill = lerpColor(p.borderStrong, p.green, geminiAnim);
    drawRoundedRect(tx, ty, trackW, trackH, trackH * 0.5f, trackFill, trackFill, 0.0f);

    float knobR = (trackH - s(4.0f)) * 0.5f;
    float knobXMin = tx + s(2.0f);
    float knobXMax = tx + trackW - s(2.0f) - knobR * 2.0f;
    float knobX = knobXMin + (knobXMax - knobXMin) * geminiAnim;
    sf::CircleShape knob(knobR);
    knob.setFillColor(sf::Color::White);
    knob.setPosition({snapPx(knobX), snapPx(ty + s(2.0f))});
    window.draw(knob);

    drawText(gLbl, tx + trackW + s(7.0f), pillY + (pillH - static_cast<float>(ctrlSz) * 1.25f) * 0.5f,
             ctrlSz, app.isGeminiEnabled() ? p.text : p.muted);

    // 3e. Compact Global Zoom Pill (- 100% +)
    rx -= gap;
    int pct = static_cast<int>(uiScale * 100.0f + 0.5f);
    MyString pctStr = fmtInt(pct) + MyString("%");
    float pctW = measureTextWidth(MyString("125%"), ctrlSz);
    float btnW = s(20.0f);
    float zW = btnW * 2.0f + pctW + s(12.0f);
    rx -= zW;

    drawRoundedRect(rx, pillY, zW, pillH, pillH * 0.5f, p.surface, p.border, 1.0f);
    zoomMinusRect = ClickRect(rx + s(2.0f), pillY + s(2.0f), btnW, pillH - s(4.0f));
    zoomPlusRect = ClickRect(rx + zW - btnW - s(2.0f), pillY + s(2.0f), btnW, pillH - s(4.0f));

    drawText(MyString("-"), zoomMinusRect.x + s(6.0f), pillY + s(5.0f), ctrlSz,
             zoomMinusRect.contains(mx, my) ? p.coral : p.muted, true, true);
    float pw = measureTextWidth(pctStr, ctrlSz);
    drawText(pctStr, rx + (zW - pw) * 0.5f, pillY + (pillH - static_cast<float>(ctrlSz) * 1.25f) * 0.5f,
             ctrlSz, p.text);
    drawText(MyString("+"), zoomPlusRect.x + s(5.0f), pillY + s(5.0f), ctrlSz,
             zoomPlusRect.contains(mx, my) ? p.coral : p.muted, true, true);
}

void GUIManager::drawHeroBento(const ThemePalette& p, float areaX, float areaW, float mx, float my) {
    bentoCardRects.clear();
    extraPresetRects.clear();

    const CorpusStats& st = app.getStats();
    const DynamicArray<PresetQuery>& presets = app.getPresets();

    // Centered 740px column for home layout and starter query cards
    float contentW = minF(s(740.0f), areaW - s(64.0f));
    float cx = areaX + (areaW - contentW) * 0.5f;
    float y = getTopBarH() + s(46.0f);

    // 1. Centered Emblem + Coral Eyebrow
    float embSz = s(48.0f);
    drawCrispVectorLogo(cx + (contentW - embSz) * 0.5f, y, embSz);
    y += embSz + s(14.0f);

    MyString eyebrow("CS-216 PROJECT #2  |  NLP & INFORMATION RETRIEVAL");
    unsigned int eyeSz = fontPx(11);
    float ew = measureTextWidth(eyebrow, eyeSz, false, true);
    drawText(eyebrow, cx + (contentW - ew) * 0.5f, y, eyeSz, p.coral, false, true);
    y += s(22.0f);

    // 2. Two-line, two-tone Hero display title
    unsigned int hSz = fontPx(34);
    MyString p1("Ask anything across ");
    MyString p2("138 AMI");
    float w1 = measureTextWidth(p1, hSz, false, true);
    float w2 = measureTextWidth(p2, hSz, false, true);
    float row1X = cx + (contentW - (w1 + w2)) * 0.5f;
    drawText(p1, row1X, y, hSz, p.text, false, true);
    drawText(p2, row1X + w1, y, hSz, p.blue, false, true);
    y += s(40.0f);

    MyString p3("design meetings");
    float w3 = measureTextWidth(p3, hSz, false, true);
    drawText(p3, cx + (contentW - w3) * 0.5f, y, hSz, p.coral, false, true);
    y += s(48.0f);

    // 3. Corpus summary line
    MyString sub = fmtInt(app.getTeams().size()) + MyString(" Teams  |  ")
        + fmtInt(st.totalTurns) + MyString(" Spoken Turns  |  O(1) Team Hash + BM25 + WeightedGraph");
    unsigned int subSz = fontPx(12);
    float sw = measureTextWidth(sub, subSz);
    drawText(sub, cx + (contentW - sw) * 0.5f, y, subSz, p.muted);
    y += s(40.0f);

    // 4. Section header + quick global scale preset pills (synced with uiScale)
    drawText(MyString("SAMPLE QUERIES"), cx, y + s(4.0f), fontPx(11), p.muted, false, true);

    float zx = cx + contentW;
    const float zScales[3] = { 1.25f, 1.15f, 1.00f };
    const char* zNames[3] = { "1.25x", "1.15x", "1.0x" };
    unsigned int zSz = fontPx(10);
    for (int zi = 0; zi < 3; ++zi) {
        int slot = 2 - zi; // store 1.0x=0, 1.15x=1, 1.25x=2
        float pw = measureTextWidth(MyString(zNames[zi]), zSz) + s(18.0f);
        zx -= pw;
        ClickRect zr(zx, y, pw, s(24.0f));
        zoomPresetRects[slot] = zr;
        bool act = absF(uiScale - zScales[zi]) < 0.03f;
        drawPill(MyString(zNames[zi]), zr.x, zr.y, zr.h,
                 act ? p.coral : p.surface,
                 act ? p.coral : p.border,
                 act ? sf::Color::White : p.muted,
                 zSz, s(9.0f));
        zx -= s(6.0f);
    }
    drawText(MyString("Zoom:"), zx - s(38.0f), y + s(4.0f), zSz, p.muted);
    y += s(34.0f);

    // 5. 2x2 starter query cards
    float gap = s(12.0f);
    float cardW = (contentW - gap) * 0.5f;
    float cardH = s(96.0f);
    int bentoCount = minF(4, presets.size());

    for (int i = 0; i < bentoCount; ++i) {
        int col = i % 2;
        int row = i / 2;
        float bx = cx + static_cast<float>(col) * (cardW + gap);
        float by = y + static_cast<float>(row) * (cardH + gap);
        ClickRect cr(bx, by, cardW, cardH);
        bentoCardRects.pushBack(cr);
        bool hov = cr.contains(mx, my);

        drawRoundedRect(bx, by, cardW, cardH, s(14.0f),
                        hov ? p.surfaceAlt : p.surface,
                        hov ? p.coral : p.border,
                        1.0f);

        drawText(presets[i].category, bx + s(16.0f), by + s(14.0f), fontPx(10), p.coral, false, true);

        float stw = measureTextWidth(presets[i].teamFilter, fontPx(10), true);
        drawText(presets[i].teamFilter, bx + cardW - stw - s(16.0f), by + s(14.0f),
                 fontPx(10), p.muted, true);

        MyString wLabel = wrapTextManual(presets[i].label, uiFont, fontPx(13), cardW - s(32.0f), true);
        drawText(wLabel, bx + s(16.0f), by + s(38.0f), fontPx(13), p.text, false, true);
    }

    y += 2.0f * cardH + gap + s(16.0f);

    // 6. Quiet Secondary Presets Row (clean borderless/soft pills)
    if (presets.size() > 4) {
        float px = cx;
        for (int i = 4; i < presets.size(); ++i) {
            unsigned int chipSz = fontPx(10);
            MyString lbl = presets[i].label;
            float cw = measureTextWidth(lbl, chipSz) + s(20.0f);
            if (px + cw > cx + contentW) {
                px = cx;
                y += s(28.0f);
            }
            ClickRect pr(px, y, cw, s(24.0f));
            extraPresetRects.pushBack(pr);
            bool hov = pr.contains(mx, my);
            drawPill(lbl, pr.x, pr.y, pr.h,
                     hov ? p.surfaceAlt : p.surface,
                     hov ? p.blue : p.border,
                     hov ? p.text : p.muted,
                     chipSz, s(10.0f));
            px += cw + s(8.0f);
        }
    }
}

void GUIManager::drawSearchConversation(const ThemePalette& p, float areaX, float areaW, float mx, float my) {
    citationPillRects.clear();
    rawResultCardRects.clear();

    float topBar = getTopBarH();
    float dockY = getDockY();
    float subBarH = s(36.0f);
    float subBarY = topBar + s(6.0f);

    // Centered 780px column for trace, answer, and evidence cards
    float colW = minF(s(780.0f), areaW - s(48.0f));
    float colX = areaX + (areaW - colW) * 0.5f;

    // 1. Quiet Sub-Navigation Row
    float sx = colX;
    unsigned int toolSz = fontPx(11);
    float btnH = s(26.0f);

    MyString homeLbl("<- Hero");
    float homeW = measureTextWidth(homeLbl, toolSz) + s(18.0f);
    homePillRect = ClickRect(sx, subBarY + s(4.0f), homeW, btnH);
    drawPill(homeLbl, homePillRect.x, homePillRect.y, btnH,
             homePillRect.contains(mx, my) ? p.surfaceAlt : p.surface, p.border, p.text, toolSz, s(9.0f));
    sx += homeW + s(6.0f);

    MyString backLbl = MyString("< Back (") + fmtInt(app.getHistoryCount()) + MyString(")");
    float backW = measureTextWidth(backLbl, toolSz) + s(18.0f);
    backPillRect = ClickRect(sx, subBarY + s(4.0f), backW, btnH);
    drawPill(backLbl, backPillRect.x, backPillRect.y, btnH,
             p.surface, p.border, app.getHistoryCount() > 0 ? p.text : p.muted, toolSz, s(9.0f));
    sx += backW + s(6.0f);

    MyString fwdLbl = MyString("Fwd (") + fmtInt(app.getForwardCount()) + MyString(") >");
    float fwdW = measureTextWidth(fwdLbl, toolSz) + s(18.0f);
    forwardPillRect = ClickRect(sx, subBarY + s(4.0f), fwdW, btnH);
    drawPill(fwdLbl, forwardPillRect.x, forwardPillRect.y, btnH,
             p.surface, p.border, app.getForwardCount() > 0 ? p.text : p.muted, toolSz, s(9.0f));
    sx += fwdW + s(10.0f);

    const SearchDiagnostics& diag = app.getDiagnostics();
    MyString scopeStr = app.getEffectiveTeamFilter().equals("ALL")
        ? MyString("Scope: All 35 Teams")
        : (MyString("TeamHash: ") + app.getEffectiveTeamFilter());
    drawPill(scopeStr, sx, subBarY + s(4.0f), btnH, p.surface, p.border, p.blue, toolSz, s(10.0f));

    // Subtle Right Quick Links
    float rx = colX + colW;
    MyString briefLbl("Pre-Brief ->");
    float brW = measureTextWidth(briefLbl, toolSz) + s(18.0f);
    rx -= brW;
    openBriefBtnRect = ClickRect(rx, subBarY + s(4.0f), brW, btnH);
    drawPill(briefLbl, rx, subBarY + s(4.0f), btnH, p.surface, p.border, p.amber, toolSz, s(9.0f));

    rx -= s(6.0f);
    MyString gLbl("Graph View ->");
    float gW = measureTextWidth(gLbl, toolSz) + s(18.0f);
    rx -= gW;
    openGraphBtnRect = ClickRect(rx, subBarY + s(4.0f), gW, btnH);
    drawPill(gLbl, rx, subBarY + s(4.0f), btnH, p.surface, p.border, p.blue, toolSz, s(9.0f));

    // Scrollable Area
    float contentTop = subBarY + subBarH;
    float contentBottom = dockY - s(8.0f);
    float viewH = maxF(120.0f, contentBottom - contentTop);

    sf::View prevView = pushClippedViewport(window, winW, winH, areaX, contentTop, areaW, viewH);

    float y = contentTop + s(12.0f) - mainScrollY;
    float startY = y;

    // 2. Right-Aligned Conversational User Query Bubble (#282A2C dark / #EDE5D8 light)
    unsigned int qSz = fontPx(13);
    float bubbleMaxW = minF(colW * 0.78f, s(580.0f));
    MyString wrappedQuery = wrapTextManual(app.getCurrentQuery(), uiFont, qSz, bubbleMaxW - s(32.0f), false);
    int qLines = countLines(wrappedQuery);
    float qW = clampF(measureTextWidth(wrappedQuery, qSz) + s(34.0f), s(180.0f), bubbleMaxW);
    if (qLines > 1) qW = bubbleMaxW;
    float qH = s(22.0f) + static_cast<float>(qLines) * (static_cast<float>(qSz) * 1.38f);
    drawRoundedRect(colX + colW - qW, y, qW, qH, s(16.0f), p.surfaceAlt, p.border, 1.0f);
    drawText(wrappedQuery, colX + colW - qW + s(16.0f), y + s(11.0f), qSz, p.text);
    y += qH + s(16.0f);

    // 3. Main Answer Card (retrieval trace, answer text, citations, actions)
    double totalPipelineMs = app.getLastTrieMs() + app.getLastSearchMs() + app.getLastGraphMs();
    MyString modeTag = diag.usedSubstringFallback
        ? MyString("SUBSTR")
        : (diag.usedOrFallback ? MyString("OR Union") : MyString("Exact AND"));

    unsigned int trSz = fontPx(11);
    float trLH = static_cast<float>(trSz) * 1.40f;
    float innerW = colW - s(40.0f);

    MyString step1 = MyString("1. Tokens & Stemming:  Raw=") + fmtInt(diag.rawTokens)
        + MyString(" | Pruned ") + fmtInt(diag.prunedStopwords) + MyString(" [")
        + (diag.prunedStopwordsStr.isEmpty() ? MyString("-") : diag.prunedStopwordsStr) + MyString("] | Active: ")
        + (diag.activeTermsStr.isEmpty() ? MyString("(raw)") : diag.activeTermsStr);
    MyString scopeTag = diag.usedTeamPartition
        ? (MyString("TeamHash[") + app.getEffectiveTeamFilter()
           + (diag.meetingScopeStr.isEmpty() ? MyString("") : (MyString("->") + diag.meetingScopeStr))
           + MyString("] O(1)"))
        : (diag.meetingScopeStr.isEmpty()
           ? MyString("Global HashTable")
           : (MyString("Global->") + diag.meetingScopeStr));
    MyString step2 = MyString("2. Index Merge:  ")
        + scopeTag
        + MyString(" | Scanned ") + fmtInt(diag.scannedCorpusTurns) + MyString(" turns | AND=")
        + fmtInt(diag.andCandidateCount) + MyString(", OR=") + fmtInt(diag.unionCandidateCount)
        + MyString(" | ") + (diag.postingSummaryStr.isEmpty() ? MyString("Substring scan") : diag.postingSummaryStr);
    MyString step3 = MyString("3. BM25 + Stage + DLL:  Okapi BM25 + d>c>b>a + MaxHeap Top-K (")
        + fmtDouble(diag.heapRankMs, 3) + MyString(" ms) + DoublyLinkedList t-1<->t<->t+1");
    MyString step4 = MyString("4. Graph & Synthesis:  BFS/Dijkstra (")
        + fmtDouble(app.getLastGraphMs(), 2) + MyString(" ms) | ")
        + (app.isSummaryPending() ? MyString("Gemini running async...")
                                  : (app.didSummaryUseGemini() ? MyString("Gemini ") : MyString("Offline ")))
        + fmtDouble(app.getLastGeminiMs(), 1) + MyString(" ms");

    MyString w1 = wrapTextManual(step1, uiFont, trSz, innerW - s(24.0f), false);
    MyString w2 = wrapTextManual(step2, uiFont, trSz, innerW - s(24.0f), false);
    MyString w3 = wrapTextManual(step3, uiFont, trSz, innerW - s(24.0f), false);
    MyString w4 = wrapTextManual(step4, uiFont, trSz, innerW - s(24.0f), false);

    float traceBoxH = s(34.0f);
    if (traceExpanded) {
        int lns = countLines(w1) + countLines(w2) + countLines(w3) + countLines(w4);
        traceBoxH = s(44.0f) + static_cast<float>(lns) * trLH + s(18.0f);
    }

    unsigned int ansSz = fontPx(13);
    float ansLH = static_cast<float>(ansSz) * 1.46f;
    MyString wrappedAns = wrapTextManual(app.getSummaryText(), uiFont, ansSz, innerW, false);
    int ansLines = countLines(wrappedAns);

    const DynamicArray<SearchResult>& results = app.getResults();
    int citeCount = minF(5, results.size());
    float citeH = (citeCount > 0) ? s(34.0f) : 0.0f;

    float cardH = s(52.0f) + traceBoxH + s(16.0f) + static_cast<float>(ansLines) * ansLH + citeH + s(46.0f);
    drawRoundedRect(colX, y, colW, cardH, s(14.0f), p.surface, p.border, 1.0f);

    // Card Header inside Unified Response Card
    float cy = y + s(16.0f);
    drawCrispVectorLogo(colX + s(18.0f), cy, s(22.0f));
    drawText(MyString("AI Search Agent"), colX + s(48.0f), cy + s(3.0f), fontPx(13), p.text, false, true);

    MyString statusChip = app.isSummaryPending()
        ? MyString("Synthesizing...")
        : (app.didSummaryUseGemini()
               ? (fmtDouble(totalPipelineMs, 2) + MyString(" ms  |  ") + app.getGeminiModelName())
               : (fmtDouble(totalPipelineMs, 2) + MyString(" ms  |  Offline Mode")));
    float scW = measureTextWidth(statusChip, fontPx(10)) + s(26.0f);
    drawPill(statusChip, colX + colW - scW - s(18.0f), cy, s(24.0f),
             p.surfaceAlt, p.border, app.didSummaryUseGemini() ? p.green : p.muted,
             fontPx(10), s(10.0f), true, app.didSummaryUseGemini() ? p.green : p.amber);
    cy += s(34.0f);

    // Quiet Collapsible Trace Accordion inside Agent Card
    float trX = colX + s(18.0f);
    drawRoundedRect(trX, cy, innerW, traceBoxH, s(10.0f), p.bg, p.border, 1.0f);
    traceToggleRect = clipClickRect(ClickRect(trX, cy, innerW, s(34.0f)), contentTop, contentBottom);

    MyString trHead = MyString("Thinking & Retrieval Trace  |  ")
        + (diag.usedTeamPartition ? app.getEffectiveTeamFilter() : MyString("Global"))
        + MyString("  |  ") + modeTag + MyString("  |  ") + fmtInt(results.size()) + MyString(" hits");
    drawText(trHead, trX + s(12.0f), cy + s(9.0f), fontPx(11), p.blue, false, true);
    MyString togLbl = traceExpanded ? MyString("Hide ^") : MyString("Expand v");
    drawText(togLbl, trX + innerW - measureTextWidth(togLbl, fontPx(10)) - s(12.0f),
             cy + s(10.0f), fontPx(10), p.muted);

    if (traceExpanded) {
        float ty = cy + s(36.0f);
        drawText(w1, trX + s(12.0f), ty, trSz, p.muted);
        ty += static_cast<float>(countLines(w1)) * trLH + s(4.0f);
        drawText(w2, trX + s(12.0f), ty, trSz, p.text);
        ty += static_cast<float>(countLines(w2)) * trLH + s(4.0f);
        drawText(w3, trX + s(12.0f), ty, trSz, p.muted);
        ty += static_cast<float>(countLines(w3)) * trLH + s(4.0f);
        drawText(w4, trX + s(12.0f), ty, trSz, p.amber);
    }
    cy += traceBoxH + s(14.0f);

    // Clean Synthesized Answer Prose
    drawText(wrappedAns, colX + s(18.0f), cy, ansSz, p.text);
    cy += static_cast<float>(ansLines) * ansLH + s(12.0f);

    // Subtle Sapphire Citation Chips
    if (citeCount > 0) {
        float cpx = colX + s(18.0f);
        for (int i = 0; i < citeCount; ++i) {
            TurnNode* t = results[i].turn;
            if (!t) continue;
            MyString cText = MyString("[") + t->meetingId + MyString(" ") + t->timestamp + MyString("]");
            float pw = measureTextWidth(cText, fontPx(10)) + s(16.0f);
            if (cpx + pw > colX + colW - s(18.0f)) break;
            ClickRect cr(cpx, cy, pw, s(24.0f));
            citationPillRects.pushBack(clipClickRect(cr, contentTop, contentBottom));
            bool sel = (i == app.getSelectedResultIdx());
            drawPill(cText, cr.x, cr.y, cr.h,
                     sel ? p.blueBg : p.surfaceAlt,
                     sel ? p.blue : p.border,
                     sel ? p.blue : p.blue,
                     fontPx(10), s(8.0f));
            cpx += pw + s(6.0f);
        }
        cy += citeH;
    }

    // Bottom Quiet Card Action Bar: View in Canvas | Listen | Stop
    float actY = y + cardH - s(36.0f);
    float bx = colX + s(18.0f);
    unsigned int actSz = fontPx(11);
    float actH = s(24.0f);

    MyString rcLbl("View Full Raw Transcript");
    float rcW = measureTextWidth(rcLbl, actSz) + s(20.0f);
    openCanvasBtnRect = clipClickRect(ClickRect(bx, actY, rcW, actH), contentTop, contentBottom);
    drawPill(rcLbl, bx, actY, actH, p.surfaceAlt, p.border, p.text, actSz, s(10.0f));
    bx += rcW + s(8.0f);

    MyString lisLbl = app.isSpeaking() ? MyString("Speaking...") : MyString("Listen");
    float lisW = measureTextWidth(lisLbl, actSz) + s(18.0f);
    listenBtnRect = clipClickRect(ClickRect(bx, actY, lisW, actH), contentTop, contentBottom);
    drawPill(lisLbl, bx, actY, actH, p.surfaceAlt, p.border, p.blue, actSz, s(9.0f));
    bx += lisW + s(6.0f);

    MyString stopLbl("Stop");
    float stW = measureTextWidth(stopLbl, actSz) + s(16.0f);
    stopVoiceBtnRect = clipClickRect(ClickRect(bx, actY, stW, actH), contentTop, contentBottom);
    drawPill(stopLbl, bx, actY, actH, p.surfaceAlt, p.border,
             app.isSpeaking() ? p.red : p.muted, actSz, s(8.0f));

    y += cardH + s(18.0f);

    // 4. Ranked verbatim transcript hits (shows Top 6 by default, expandable)
    int visibleLimit = showAllRawResults ? results.size() : minF(6, results.size());
    MyString rawHeader = MyString("GROUNDED VERBATIM HITS (") + fmtInt(visibleLimit)
        + MyString(" of ") + fmtInt(results.size()) + MyString(")");
    drawText(rawHeader, colX, y + s(4.0f), fontPx(11), p.muted, false, true);

    if (results.size() > 6) {
        MyString togAllLbl = showAllRawResults
            ? MyString("Show Top 6")
            : (MyString("Show all ") + fmtInt(results.size()) + MyString(" hits"));
        float tw = measureTextWidth(togAllLbl, fontPx(10)) + s(18.0f);
        toggleAllResultsRect = clipClickRect(ClickRect(colX + colW - tw, y, tw, s(22.0f)), contentTop, contentBottom);
        drawPill(togAllLbl, colX + colW - tw, y, s(22.0f), p.surface, p.border, p.blue, fontPx(10), s(9.0f));
    } else {
        toggleAllResultsRect = ClickRect();
    }
    y += s(28.0f);

    if (results.isEmpty()) {
        drawRoundedRect(colX, y, colW, s(64.0f), s(12.0f), p.surface, p.border, 1.0f);
        drawText(MyString("No matching turns found. Try switching Team Scope to All Teams or unlocking Quarantine."),
                 colX + s(16.0f), y + s(22.0f), fontPx(12), p.muted);
        y += s(76.0f);
    } else {
        unsigned int bodySz = fontPx(12);
        float bodyLH = static_cast<float>(bodySz) * 1.42f;
        for (int i = 0; i < visibleLimit; ++i) {
            const SearchResult& r = results[i];
            TurnNode* t = r.turn;
            if (!t) continue;
            bool isSel = (i == app.getSelectedResultIdx());

            MyString wBody = wrapTextManual(t->text, uiFont, bodySz, colW - s(36.0f), false);
            int bLines = countLines(wBody);
            float rh = s(36.0f) + static_cast<float>(bLines) * bodyLH + s(12.0f);

            ClickRect rr(colX, y, colW, rh);
            rawResultCardRects.pushBack(clipClickRect(rr, contentTop, contentBottom));
            bool hov = rr.contains(mx, my) && my >= contentTop && my <= contentBottom;

            drawRoundedRect(colX, y, colW, rh, s(12.0f),
                            isSel ? p.surfaceAlt : p.surface,
                            isSel ? p.coral : (hov ? p.borderStrong : p.border),
                            isSel ? 1.3f : 1.0f);

            MyString rankTag = MyString("#") + fmtInt(i + 1) + MyString("  ")
                + t->meetingId + MyString("  |  ") + t->timestamp + MyString("  |  ")
                + t->speaker + MyString(" [") + t->speakerRole + MyString("]");
            drawText(rankTag, colX + s(16.0f), y + s(10.0f), fontPx(11),
                     isSel ? p.coral : p.blue, false, true);

            MyString matchKind = r.isSubstringHit ? MyString("SUBSTR") : (r.isAndMatch ? MyString("AND") : MyString("OR"));
            MyString scoreTag = matchKind + MyString("  ") + fmtDouble(r.finalScore, 2);
            float stw = measureTextWidth(scoreTag, fontPx(10), true);
            drawText(scoreTag, colX + colW - stw - s(16.0f), y + s(11.0f), fontPx(10), p.muted, true);

            drawText(wBody, colX + s(16.0f), y + s(32.0f), bodySz, p.text);
            y += rh + s(8.0f);
        }
    }

    mainContentH = (y - startY) + s(24.0f);
    window.setView(prevView);
}

void GUIManager::drawBriefingMode(const ThemePalette& p, float areaX, float areaW, float mx, float my) {
    briefTeamRects.clear();
    briefEvidenceRects.clear();

    if (app.getBriefTeamId().isEmpty()) {
        app.generateTeamPreBrief(MyString("TS3012"), true);
    }

    float topBar = getTopBarH();
    float dockY = getDockY();
    float contentTop = topBar + s(6.0f);
    float viewH = maxF(160.0f, dockY - s(8.0f) - contentTop);

    float colW = minF(s(800.0f), areaW - s(48.0f));
    float colX = areaX + (areaW - colW) * 0.5f;

    sf::View prevView = pushClippedViewport(window, winW, winH, areaX, contentTop, areaW, viewH);

    float y = contentTop + s(12.0f) - briefScrollY;
    float startY = y;

    // 1. Clean Single Header Control Bar (Team Switcher Trigger + Blocked Proof + Actions)
    float headH = s(76.0f);
    drawRoundedRect(colX, y, colW, headH, s(14.0f), p.surface, p.border, 1.0f);

    drawText(MyString("PRE-MEETING INTELLIGENCE BRIEF"),
             colX + s(18.0f), y + s(12.0f), fontPx(14), p.text, false, true);

    MyString proofLine = MyString("Allowed: ") + app.getBriefAllowedMeetings()
        + MyString("   |   Blocked Final Meeting: ") + app.getBriefBlockedMeeting()
        + MyString(" (0% Leakage)   |   ") + fmtDouble(app.getBriefLatencyMs(), 1) + MyString(" ms");
    drawText(proofLine, colX + s(18.0f), y + s(44.0f), fontPx(11), p.green);

    // Top-right Controls inside Brief Header
    float rx = colX + colW - s(16.0f);
    float bh = s(26.0f);
    unsigned int bSz = fontPx(11);

    MyString stopLbl("Stop");
    float stW = measureTextWidth(stopLbl, bSz) + s(16.0f);
    rx -= stW;
    briefStopBtnRect = clipClickRect(ClickRect(rx, y + s(12.0f), stW, bh), contentTop, dockY - s(8.0f));
    drawPill(stopLbl, rx, y + s(12.0f), bh, p.surfaceAlt, p.border,
             app.isSpeaking() ? p.red : p.muted, bSz, s(8.0f));

    rx -= s(6.0f);
    MyString lisLbl("Listen");
    float lisW = measureTextWidth(lisLbl, bSz) + s(18.0f);
    rx -= lisW;
    briefListenBtnRect = clipClickRect(ClickRect(rx, y + s(12.0f), lisW, bh), contentTop, dockY - s(8.0f));
    drawPill(lisLbl, rx, y + s(12.0f), bh, p.surfaceAlt, p.border, p.blue, bSz, s(9.0f));

    rx -= s(6.0f);
    MyString regLbl("Regenerate");
    float regW = measureTextWidth(regLbl, bSz) + s(18.0f);
    rx -= regW;
    briefGenBtnRect = clipClickRect(ClickRect(rx, y + s(12.0f), regW, bh), contentTop, dockY - s(8.0f));
    drawPill(regLbl, rx, y + s(12.0f), bh, p.surfaceAlt, p.border, p.coral, bSz, s(9.0f));

    rx -= s(6.0f);
    MyString swLbl = MyString("Team: ") + app.getBriefTeamId() + MyString(" v");
    float swW = measureTextWidth(swLbl, bSz) + s(20.0f);
    rx -= swW;
    briefTeamDropRect = clipClickRect(ClickRect(rx, y + s(12.0f), swW, bh), contentTop, dockY - s(8.0f));
    drawPill(swLbl, rx, y + s(12.0f), bh,
             briefTeamMenuOpen ? p.blueBg : p.surfaceAlt,
             briefTeamMenuOpen ? p.blue : p.borderStrong,
             p.amber, bSz, s(10.0f));

    y += headH + s(14.0f);

    // 2. Unified 4-Section Executive Brief Card
    unsigned int brSz = fontPx(13);
    float brLH = static_cast<float>(brSz) * 1.46f;
    MyString wrappedBrief = wrapTextManual(app.getBriefText(), uiFont, brSz, colW - s(40.0f), false);
    int brLines = countLines(wrappedBrief);
    float briefCardH = s(44.0f) + static_cast<float>(brLines) * brLH + s(14.0f);

    drawRoundedRect(colX, y, colW, briefCardH, s(14.0f), p.surface, p.border, 1.0f);
    drawText(MyString("EXECUTIVE DOSSIER  (STRICTLY PRIOR MEETINGS ONLY)"),
             colX + s(18.0f), y + s(14.0f), fontPx(11), p.coral, false, true);
    drawText(wrappedBrief, colX + s(18.0f), y + s(38.0f), brSz, p.text);
    y += briefCardH + s(18.0f);

    // 3. Clean Prior-Meeting Grounding Quotes
    const DynamicArray<TurnNode*>& evTurns = app.getBriefEvidenceTurns();
    drawText(MyString("PRIOR-MEETING QUOTES (") + fmtInt(evTurns.size()) + MyString(") - CLICK TO OPEN RAW TRANSCRIPT"),
             colX, y, fontPx(11), p.muted, false, true);
    y += s(22.0f);

    for (int i = 0; i < evTurns.size(); ++i) {
        TurnNode* t = evTurns[i];
        if (!t) continue;
        MyString wEv = wrapTextManual(t->text, uiFont, fontPx(12), colW - s(36.0f), false);
        float eh = s(36.0f) + static_cast<float>(countLines(wEv)) * (static_cast<float>(fontPx(12)) * 1.40f) + s(10.0f);
        ClickRect er(colX, y, colW, eh);
        briefEvidenceRects.pushBack(clipClickRect(er, contentTop, dockY - s(8.0f)));
        bool hov = er.contains(mx, my) && my >= contentTop && my <= dockY - s(8.0f);

        drawRoundedRect(colX, y, colW, eh, s(12.0f),
                        hov ? p.surfaceAlt : p.surface,
                        hov ? p.coral : p.border, 1.0f);
        MyString hdr = t->meetingId + MyString("  |  ") + t->timestamp + MyString("  |  ")
            + t->speaker + MyString(" [") + t->speakerRole + MyString("]");
        drawText(hdr, colX + s(16.0f), y + s(10.0f), fontPx(11), p.blue, false, true);
        drawText(wEv, colX + s(16.0f), y + s(30.0f), fontPx(12), p.text);
        y += eh + s(8.0f);
    }

    briefContentH = (y - startY) + s(24.0f);
    window.setView(prevView);

    // 4. Optional Clean 35-Team Picker Overlay when user clicks "Team: IS1005 v"
    if (briefTeamMenuOpen) {
        const DynamicArray<MyString>& allTeams = app.getTeams();
        int cols = 7;
        int rows = (allTeams.size() + cols - 1) / cols;
        float cW = s(86.0f);
        float cH = s(28.0f);
        float cGap = s(6.0f);
        float popW = static_cast<float>(cols) * cW + static_cast<float>(cols - 1) * cGap + s(24.0f);
        float popH = s(40.0f) + static_cast<float>(rows) * (cH + cGap) + s(8.0f);
        float popX = colX + colW - popW;
        float popY = topBar + s(56.0f);

        drawRoundedRect(popX, popY, popW, popH, s(14.0f), p.surfaceAlt, p.borderStrong, 1.2f);
        drawText(MyString("SELECT ANY OF THE 35 AMI TEAMS (FINAL STAGE AUTO-BLOCKED):"),
                 popX + s(12.0f), popY + s(10.0f), fontPx(10), p.amber, false, true);

        const TeamIndexTable& tTable = app.getTeamTable();
        for (int i = 0; i < allTeams.size(); ++i) {
            int col = i % cols;
            int row = i / cols;
            float bx = popX + s(12.0f) + static_cast<float>(col) * (cW + cGap);
            float by = popY + s(32.0f) + static_cast<float>(row) * (cH + cGap);
            ClickRect tr(bx, by, cW, cH);
            briefTeamRects.pushBack(tr);
            bool act = allTeams[i].equalsIgnoreCase(app.getBriefTeamId().c_str());
            bool hov = tr.contains(mx, my);
            char lastSt = tTable.getLastStage(allTeams[i]);
            MyString lbl = allTeams[i] + MyString(" -") + fmtChar(lastSt);

            drawRoundedRect(bx, by, cW, cH, s(7.0f),
                            act ? p.amberBg : (hov ? p.surface : p.bg),
                            act ? p.amber : p.border, act ? 1.3f : 1.0f);
            drawText(lbl, bx + s(8.0f), by + s(6.0f), fontPx(10), act ? p.amber : p.text, true, act);
        }
    }
}

void GUIManager::drawGraphExplorerMode(const ThemePalette& p, float areaX, float areaW, float mx, float my) {
    graphExplorerNodeRects.clear();
    graphExplorerNodeIds.clear();
    graphSidebarRecRects.clear();
    graphSidebarRecIds.clear();
    graphMeetingChipRects.clear();
    graphMeetingChipIds.clear();
    hoveredGraphNodeIdx = -1;

    float topBar = getTopBarH();
    float dockY = getDockY();
    float pad = s(18.0f);
    float totalH = dockY - topBar - pad * 1.4f;
    float sideW = minF(s(320.0f), areaW * 0.31f);
    float canvasW = areaW - sideW - pad * 3.0f;
    float canvasX = areaX + pad;
    float canvasY = topBar + pad * 0.7f;
    float sideX = canvasX + canvasW + pad;

    const WeightedGraph& graph = app.getGraph();
    const DynamicArray<GraphRec>& recs = app.getGraphRecommendations();
    const DynamicArray<int>& dTrail = app.getDijkstraTrail();

    TurnNode* sel = app.getSelectedTurn();
    int centerIdx = (sel && sel->meetingIdx >= 0 && sel->meetingIdx < graph.getNodeCount())
        ? sel->meetingIdx : 0;

    DynamicArray<int> ring1(8);
    DynamicArray<int> ring2(12);
    auto isAdded = [&](int mIdx) -> bool {
        if (mIdx == centerIdx) return true;
        if (ring1.contains(mIdx)) return true;
        if (ring2.contains(mIdx)) return true;
        return false;
    };

    if (centerIdx >= 0 && centerIdx < graph.getNodeCount()) {
        const MeetingNode& cNode = graph.getNode(centerIdx);
        for (int i = 0; i < cNode.adj.size() && ring1.size() < 6; ++i) {
            int nb = cNode.adj[i].targetIdx;
            if (nb >= 0 && nb < graph.getNodeCount() && !isAdded(nb)) {
                if (!app.isQuarantineEnabled() || !graph.getNode(nb).meetingId.equalsIgnoreCase("TS3012d")) {
                    ring1.pushBack(nb);
                }
            }
        }
    }
    for (int i = 0; i < recs.size() && (ring1.size() + ring2.size()) < 14; ++i) {
        int nb = recs[i].meetingIdx;
        if (nb >= 0 && nb < graph.getNodeCount() && !isAdded(nb)) {
            if (recs[i].hops == 1 && ring1.size() < 6) ring1.pushBack(nb);
            else if (ring2.size() < 8) ring2.pushBack(nb);
        }
    }
    for (int i = 0; i < ring1.size() && ring2.size() < 8; ++i) {
        int u = ring1[i];
        if (u < 0 || u >= graph.getNodeCount()) continue;
        const MeetingNode& r1Node = graph.getNode(u);
        for (int e = 0; e < r1Node.adj.size() && ring2.size() < 8; ++e) {
            int v = r1Node.adj[e].targetIdx;
            if (v >= 0 && v < graph.getNodeCount() && !isAdded(v)) {
                if (!app.isQuarantineEnabled() || !graph.getNode(v).meetingId.equalsIgnoreCase("TS3012d")) {
                    ring2.pushBack(v);
                }
            }
        }
    }
    for (int i = 0; i < dTrail.size(); ++i) {
        int nb = dTrail[i];
        if (nb >= 0 && nb < graph.getNodeCount() && !isAdded(nb)) {
            ring2.pushBack(nb);
        }
    }

    // 1. Main Graph Canvas Card
    drawRoundedRect(canvasX, canvasY, canvasW, totalH, s(14.0f), p.surface, p.border, 1.0f);

    float headerH = s(56.0f);
    MyString startLabel = (centerIdx >= 0 && centerIdx < graph.getNodeCount())
        ? (graph.getNode(centerIdx).meetingId + MyString("  (Team ") + graph.getNode(centerIdx).teamId + MyString(")"))
        : MyString("Corpus Root");
    drawText(MyString("Semantic Graph Explorer  |  ") + startLabel,
             canvasX + s(18.0f), canvasY + s(12.0f), fontPx(13), p.text, false, true);

    drawText(fmtInt(graph.getNodeCount()) + MyString(" vertices  |  ") + fmtInt(graph.getEdgeCount())
             + MyString(" edges  |  Left-click recenter, Right-click Dijkstra target"),
             canvasX + s(18.0f), canvasY + s(34.0f), fontPx(10), p.muted);

    const char stChars[4] = { 'a', 'b', 'c', 'd' };
    sf::Color stCols[4] = { p.blue, p.coral, p.green, p.amber };
    float lx = canvasX + canvasW - s(14.0f);
    for (int k = 3; k >= 0; --k) {
        MyString lbl = MyString("Stg ") + fmtChar(stChars[k]);
        float pw = measureTextWidth(lbl, fontPx(10)) + s(24.0f);
        lx -= pw;
        drawPill(lbl, lx, canvasY + s(12.0f), s(20.0f), p.surfaceAlt, p.border, stCols[k], fontPx(10), s(8.0f), true, stCols[k]);
        lx -= s(6.0f);
    }

    float plotY = canvasY + headerH;
    float plotH = totalH - headerH - s(16.0f);
    float cx = canvasX + canvasW * 0.5f;
    float cy = plotY + plotH * 0.50f;
    float minDim = minF(canvasW, plotH);
    float r1 = minDim * 0.25f;
    float r2 = minDim * 0.43f;

    auto drawOrbitCircle = [&](float rad) {
        sf::CircleShape ring(rad, 64);
        ring.setFillColor(sf::Color::Transparent);
        ring.setOutlineColor(p.border);
        ring.setOutlineThickness(1.0f);
        ring.setPosition({cx - rad, cy - rad});
        window.draw(ring);
    };
    drawOrbitCircle(r1);
    drawOrbitCircle(r2);

    DynamicArray<int> visNodes(20);
    DynamicArray<float> visX(20);
    DynamicArray<float> visY(20);
    DynamicArray<int> visHop(20);

    const double PI = 3.14159265358979323846;
    visNodes.pushBack(centerIdx);
    visX.pushBack(cx);
    visY.pushBack(cy);
    visHop.pushBack(0);

    for (int i = 0; i < ring1.size(); ++i) {
        double ang = -PI / 2.0 + (2.0 * PI * static_cast<double>(i)) / static_cast<double>(ring1.size());
        float nx = clampF(cx + r1 * static_cast<float>(std::cos(ang)), canvasX + s(46.0f), canvasX + canvasW - s(46.0f));
        float ny = clampF(cy + r1 * static_cast<float>(std::sin(ang)), plotY + s(36.0f), plotY + plotH - s(36.0f));
        visNodes.pushBack(ring1[i]);
        visX.pushBack(nx);
        visY.pushBack(ny);
        visHop.pushBack(1);
    }

    for (int i = 0; i < ring2.size(); ++i) {
        double ang = -PI / 2.0 + (PI / maxF(1.0f, static_cast<float>(ring2.size())))
                     + (2.0 * PI * static_cast<double>(i)) / static_cast<double>(ring2.size());
        float nx = clampF(cx + r2 * static_cast<float>(std::cos(ang)), canvasX + s(42.0f), canvasX + canvasW - s(42.0f));
        float ny = clampF(cy + r2 * static_cast<float>(std::sin(ang)), plotY + s(32.0f), plotY + plotH - s(32.0f));
        visNodes.pushBack(ring2[i]);
        visX.pushBack(nx);
        visY.pushBack(ny);
        visHop.pushBack(2);
    }

    auto findVisSlot = [&](int mIdx) -> int {
        for (int i = 0; i < visNodes.size(); ++i) {
            if (visNodes[i] == mIdx) return i;
        }
        return -1;
    };

    auto isDijkstraEdge = [&](int u, int v) -> bool {
        for (int i = 0; i + 1 < dTrail.size(); ++i) {
            if ((dTrail[i] == u && dTrail[i + 1] == v) ||
                (dTrail[i] == v && dTrail[i + 1] == u)) return true;
        }
        return false;
    };

    int edgeLabelSlot = 0;
    for (int i = 0; i < visNodes.size(); ++i) {
        int u = visNodes[i];
        if (u < 0 || u >= graph.getNodeCount()) continue;
        const MeetingNode& mNode = graph.getNode(u);
        for (int e = 0; e < mNode.adj.size(); ++e) {
            int v = mNode.adj[e].targetIdx;
            int j = findVisSlot(v);
            if (j < 0 || i >= j) continue;

            bool isPath = isDijkstraEdge(u, v);
            bool touchesCenter = (u == centerIdx || v == centerIdx);
            if (!isPath && !touchesCenter && visHop[i] == 2 && visHop[j] == 2) continue;

            float x1 = visX[i], y1 = visY[i];
            float x2 = visX[j], y2 = visY[j];
            float dx = x2 - x1, dy = y2 - y1;
            float len = std::sqrt(dx * dx + dy * dy);
            if (len < 1.0f) continue;

            float thick = isPath ? s(3.0f) : (touchesCenter ? s(1.6f) : s(1.0f));
            sf::Color eCol = isPath ? p.amber : (touchesCenter ? p.blue : p.borderStrong);
            if (!isPath && !touchesCenter) eCol.a = 140;

            sf::RectangleShape seg({len, thick});
            seg.setOrigin({0.0f, thick * 0.5f});
            seg.setPosition({x1, y1});
            seg.setRotation(sf::degrees(static_cast<float>(std::atan2(dy, dx) * 180.0 / PI)));
            seg.setFillColor(eCol);
            window.draw(seg);

            if (isPath || touchesCenter) {
                float t = 0.48f + 0.08f * static_cast<float>(edgeLabelSlot % 3);
                ++edgeLabelSlot;
                float lxMid = x1 + dx * t;
                float lyMid = y1 + dy * t;
                MyString topic1 = firstTopicWord(mNode.adj[e].sharedTopics);
                MyString eLbl = fmtDouble(mNode.adj[e].weight, 1);
                if (!topic1.isEmpty()) eLbl = eLbl + MyString(" ") + topic1;
                unsigned int esz = fontPx(9);
                float ew = measureTextWidth(eLbl, esz) + s(10.0f);
                float eh = s(17.0f);
                drawRoundedRect(lxMid - ew * 0.5f, lyMid - eh * 0.5f, ew, eh, s(6.0f),
                                p.bg, isPath ? p.amber : p.border, 1.0f);
                drawText(eLbl, lxMid - ew * 0.5f + s(5.0f), lyMid - eh * 0.5f + s(2.0f),
                         esz, isPath ? p.amber : p.muted);
            }
        }
    }

    for (int i = 0; i < visNodes.size(); ++i) {
        int mIdx = visNodes[i];
        if (mIdx < 0 || mIdx >= graph.getNodeCount()) continue;
        const MeetingNode& mn = graph.getNode(mIdx);

        float nr = (visHop[i] == 0) ? s(35.0f) : ((visHop[i] == 1) ? s(29.0f) : s(25.0f));
        float nx = visX[i], ny = visY[i];
        bool inPath = dTrail.contains(mIdx);
        bool isTarget = (dTrail.size() > 1 && dTrail[dTrail.size() - 1] == mIdx);

        sf::Color nodeCol = p.blue;
        if (mn.stage == 'b') nodeCol = p.coral;
        else if (mn.stage == 'c') nodeCol = p.green;
        else if (mn.stage == 'd') nodeCol = p.amber;

        ClickRect nBox(nx - nr, ny - nr, nr * 2.0f, nr * 2.0f);
        graphExplorerNodeRects.pushBack(nBox);
        graphExplorerNodeIds.pushBack(mIdx);
        bool hov = nBox.contains(mx, my);
        if (hov) hoveredGraphNodeIdx = mIdx;

        if (visHop[i] == 0 || isTarget || hov) {
            float haloR = nr + s(5.0f);
            sf::CircleShape halo(haloR);
            halo.setFillColor(sf::Color::Transparent);
            halo.setOutlineColor(isTarget ? p.amber : (hov ? p.blue : p.coral));
            halo.setOutlineThickness(s(1.8f));
            halo.setPosition({nx - haloR, ny - haloR});
            window.draw(halo);
        }

        sf::CircleShape circ(nr);
        circ.setFillColor(darkTheme ? p.surfaceAlt : p.surface);
        circ.setOutlineColor(inPath ? p.amber : nodeCol);
        circ.setOutlineThickness(visHop[i] == 0 ? s(2.6f) : s(2.0f));
        circ.setPosition({nx - nr, ny - nr});
        window.draw(circ);

        unsigned int idSz = (visHop[i] == 0) ? fontPx(11) : ((visHop[i] == 1) ? fontPx(10) : fontPx(9));
        float tw = measureTextWidth(mn.meetingId, idSz, true, true);
        drawText(mn.meetingId, nx - tw * 0.5f, ny - static_cast<float>(idSz) * 0.65f,
                 idSz, p.text, true, true);

        if (visHop[i] == 0) {
            MyString cTag("CENTER");
            float cw = measureTextWidth(cTag, fontPx(8), false, true);
            drawText(cTag, nx - cw * 0.5f, ny + s(7.0f), fontPx(8), p.coral, false, true);
        } else {
            MyString hopLbl = (visHop[i] == 1 ? MyString("1-hop") : MyString("2-hop"))
                + (isTarget ? MyString(" [TGT]") : MyString(""));
            float hw2 = measureTextWidth(hopLbl, fontPx(9));
            drawText(hopLbl, nx - hw2 * 0.5f, ny + nr + (isTarget ? s(7.0f) : s(4.0f)),
                     fontPx(9), isTarget ? p.amber : p.muted);
        }
    }

    if (hoveredGraphNodeIdx >= 0 && hoveredGraphNodeIdx < graph.getNodeCount()) {
        const MeetingNode& hn = graph.getNode(hoveredGraphNodeIdx);
        float tipW = minF(s(340.0f), canvasW - s(24.0f));
        float tipH = s(76.0f);
        float tipX = canvasX + s(14.0f);
        float tipY = canvasY + totalH - tipH - s(14.0f);
        drawRoundedRect(tipX, tipY, tipW, tipH, s(10.0f), p.bg, p.borderStrong, 1.1f);
        drawText(hn.meetingId + MyString(" | Team ") + hn.teamId + MyString(" | ")
                 + fmtInt(hn.turnCount) + MyString(" turns"),
                 tipX + s(12.0f), tipY + s(8.0f), fontPx(11), p.coral, false, true);
        MyString edgesInfo("Links: ");
        for (int e = 0; e < minF(3, hn.adj.size()); ++e) {
            if (e > 0) edgesInfo.append(" | ");
            edgesInfo.append(graph.getNode(hn.adj[e].targetIdx).meetingId);
            edgesInfo.append("(");
            edgesInfo.append(fmtDouble(hn.adj[e].weight, 1));
            edgesInfo.append(")");
        }
        drawText(edgesInfo, tipX + s(12.0f), tipY + s(28.0f), fontPx(10), p.text);
        drawText(MyString("Left-click: recenter   |   Right-click: Dijkstra target"),
                 tipX + s(12.0f), tipY + s(48.0f), fontPx(9), p.muted);
    }

    // 2. Right Sidebar Inspector
    drawRoundedRect(sideX, canvasY, sideW, totalH, s(14.0f), p.surface, p.border, 1.0f);
    float sy = canvasY + s(16.0f);

    drawText(MyString("DIJKSTRA SHORTEST PATH"), sideX + s(14.0f), sy, fontPx(10), p.amber, false, true);
    sy += s(18.0f);

    MyString dPathStr;
    if (dTrail.isEmpty()) {
        dPathStr = MyString("Right-click a node for custom target.");
    } else {
        for (int i = 0; i < dTrail.size(); ++i) {
            if (i > 0) dPathStr.append(" -> ");
            dPathStr.append(graph.getNode(dTrail[i]).meetingId);
        }
        dPathStr.append("\nCost: ");
        dPathStr.append(fmtDouble(app.getLastDijkstraDist(), 2));
    }
    MyString wdPath = wrapTextManual(dPathStr, monoFont, fontPx(11), sideW - s(36.0f), false);
    float dpH = s(18.0f) + static_cast<float>(countLines(wdPath)) * (static_cast<float>(fontPx(11)) * 1.4f);
    drawRoundedRect(sideX + s(12.0f), sy, sideW - s(24.0f), dpH, s(8.0f), p.amberBg, p.border, 1.0f);
    drawText(wdPath, sideX + s(20.0f), sy + s(8.0f), fontPx(11), p.amber, true);
    sy += dpH + s(14.0f);

    if (centerIdx >= 0 && centerIdx < graph.getNodeCount()) {
        const MyString& cTeam = graph.getNode(centerIdx).teamId;
        drawText(MyString("TEAM SESSIONS (") + cTeam + MyString(")"),
                 sideX + s(14.0f), sy, fontPx(10), p.muted, false, true);
        sy += s(18.0f);
        float cxp = sideX + s(12.0f);
        for (int k = 0; k < graph.getNodeCount(); ++k) {
            if (!graph.getNode(k).teamId.equals(cTeam)) continue;
            MyString ml = graph.getNode(k).meetingId;
            float mw = measureTextWidth(ml, fontPx(10), true) + s(14.0f);
            if (cxp + mw > sideX + sideW - s(12.0f)) break;
            ClickRect mr(cxp, sy, mw, s(22.0f));
            graphMeetingChipRects.pushBack(mr);
            graphMeetingChipIds.pushBack(k);
            bool active = (k == centerIdx);
            drawPill(ml, mr.x, mr.y, mr.h,
                     active ? p.coralBg : p.surfaceAlt,
                     active ? p.coral : p.border,
                     active ? p.coral : p.text,
                     fontPx(10), s(7.0f));
            cxp += mw + s(5.0f);
        }
        sy += s(32.0f);
    }

    drawText(MyString("BFS RECOMMENDATIONS (QUEUE)"), sideX + s(14.0f), sy, fontPx(10), p.blue, false, true);
    sy += s(18.0f);

    for (int i = 0; i < recs.size(); ++i) {
        if (sy + s(52.0f) > canvasY + totalH - s(10.0f)) break;
        const GraphRec& gr = recs[i];
        ClickRect rr(sideX + s(12.0f), sy, sideW - s(24.0f), s(46.0f));
        graphSidebarRecRects.pushBack(rr);
        graphSidebarRecIds.pushBack(gr.meetingIdx);
        bool hov = rr.contains(mx, my);

        drawRoundedRect(rr.x, rr.y, rr.w, rr.h, s(8.0f),
                        hov ? p.surfaceAlt : p.bg,
                        hov ? p.coral : p.border, 1.0f);
        MyString rTitle = MyString("#") + fmtInt(i + 1) + MyString(" ") + gr.meetingId
            + MyString("  (") + fmtInt(gr.hops) + MyString("-hop  w=") + fmtDouble(gr.score, 1) + MyString(")");
        drawText(rTitle, rr.x + s(10.0f), rr.y + s(6.0f), fontPx(11), hov ? p.coral : p.text, false, true);

        MyString rSub = truncateWithEllipsis(gr.viaTopics, 36);
        drawText(rSub, rr.x + s(10.0f), rr.y + s(25.0f), fontPx(10), p.muted);
        sy += s(52.0f);
    }
}

void GUIManager::drawHistoryMode(const ThemePalette& p, float areaX, float areaW, float mx, float my) {
    histRowRects.clear();
    cachedHistoryRecords.clear();

    float topBar = getTopBarH();
    float dockY = getDockY();
    float contentTop = topBar + s(10.0f);

    float colW = minF(s(800.0f), areaW - s(48.0f));
    float colX = areaX + (areaW - colW) * 0.5f;

    // 1. History DS Summary Strip
    float stripH = s(76.0f);
    drawRoundedRect(colX, contentTop + s(4.0f), colW, stripH, s(14.0f), p.surface, p.border, 1.0f);
    float sy = contentTop + s(16.0f);

    drawText(MyString("SESSION HISTORY  (DOUBLY LINKED LIST + DUAL STACKS)"),
             colX + s(18.0f), sy, fontPx(13), p.text, false, true);

    MyString dsLine = MyString("Back Stack: ") + fmtInt(app.getHistoryCount())
        + MyString("   |   Forward Stack: ") + fmtInt(app.getForwardCount())
        + MyString("   |   HistoryLog DLL: ") + fmtInt(app.getHistoryLog().size()) + MyString(" saved records");
    drawText(dsLine, colX + s(18.0f), sy + s(32.0f), fontPx(11), p.muted);

    float ax = colX + colW - s(16.0f);
    float bh = s(24.0f);
    unsigned int bSz = fontPx(11);

    MyString clrLbl("Clear Log");
    float clrW = measureTextWidth(clrLbl, bSz) + s(16.0f);
    ax -= clrW;
    histClearRect = ClickRect(ax, sy - s(2.0f), clrW, bh);
    drawPill(clrLbl, ax, sy - s(2.0f), bh, p.surfaceAlt, p.border, p.red, bSz, s(8.0f));

    ax -= s(6.0f);
    MyString redoLbl("Redo >");
    float redoW = measureTextWidth(redoLbl, bSz) + s(16.0f);
    ax -= redoW;
    histRedoRect = ClickRect(ax, sy - s(2.0f), redoW, bh);
    drawPill(redoLbl, ax, sy - s(2.0f), bh, p.surfaceAlt, p.border,
             app.getForwardCount() > 0 ? p.text : p.muted, bSz, s(8.0f));

    ax -= s(6.0f);
    MyString undoLbl("< Undo");
    float undoW = measureTextWidth(undoLbl, bSz) + s(16.0f);
    ax -= undoW;
    histUndoRect = ClickRect(ax, sy - s(2.0f), undoW, bh);
    drawPill(undoLbl, ax, sy - s(2.0f), bh, p.surfaceAlt, p.border,
             app.getHistoryCount() > 0 ? p.text : p.muted, bSz, s(8.0f));

    float listTop = contentTop + stripH + s(14.0f);
    float listH = maxF(100.0f, dockY - s(8.0f) - listTop);
    app.getHistoryLog().collectNewestFirst(cachedHistoryRecords, 80);

    sf::View prevView = pushClippedViewport(window, winW, winH, areaX, listTop, areaW, listH);

    float y = listTop + s(4.0f) - historyScrollY;
    float startY = y;

    if (cachedHistoryRecords.isEmpty()) {
        drawRoundedRect(colX, y, colW, s(68.0f), s(12.0f), p.surface, p.border, 1.0f);
        drawText(MyString("No recorded queries yet. Search any meeting or generate a Pre-Brief to log entries."),
                 colX + s(18.0f), y + s(24.0f), fontPx(12), p.muted);
        y += s(78.0f);
    } else {
        for (int i = 0; i < cachedHistoryRecords.size(); ++i) {
            const HistoryRecord& rec = cachedHistoryRecords[i];
            MyString wQ = wrapTextManual(rec.query, uiFont, fontPx(12), colW - s(36.0f), true);
            MyString wSnip = wrapTextManual(rec.topSnippet, uiFont, fontPx(11), colW - s(36.0f), false);
            float rh = s(40.0f) + static_cast<float>(countLines(wQ)) * (static_cast<float>(fontPx(12)) * 1.35f)
                       + static_cast<float>(countLines(wSnip)) * (static_cast<float>(fontPx(11)) * 1.32f) + s(12.0f);

            ClickRect rr(colX, y, colW, rh);
            histRowRects.pushBack(clipClickRect(rr, listTop, dockY - s(8.0f)));
            bool hov = rr.contains(mx, my) && my >= listTop && my <= dockY - s(8.0f);

            sf::Color mCol = p.blue;
            if (rec.mode.equals("BRIEF")) mCol = p.green;
            else if (rec.mode.equals("GRAPH")) mCol = p.amber;

            drawRoundedRect(colX, y, colW, rh, s(12.0f),
                            hov ? p.surfaceAlt : p.surface,
                            hov ? p.coral : p.border, 1.0f);

            MyString mBadge = MyString("#") + fmtInt(rec.seqId) + MyString("  ") + rec.mode;
            drawPill(mBadge, colX + s(14.0f), y + s(10.0f), s(20.0f), p.surfaceAlt, p.border, mCol, fontPx(10), s(8.0f));

            MyString meta = rec.teamScope + MyString("  |  ") + fmtInt(rec.hitCount) + MyString(" hits  |  Top: ")
                + rec.topMeeting + MyString("  |  ") + fmtDouble(rec.latencyMs, 1) + MyString(" ms");
            drawText(meta, colX + s(124.0f), y + s(12.0f), fontPx(10), p.muted);
            drawText(MyString("Replay ->"), colX + colW - s(70.0f), y + s(12.0f),
                     fontPx(10), hov ? p.coral : p.blue, false, true);

            float qy = y + s(36.0f);
            drawText(wQ, colX + s(16.0f), qy, fontPx(12), p.text, false, true);
            qy += static_cast<float>(countLines(wQ)) * (static_cast<float>(fontPx(12)) * 1.35f) + s(4.0f);
            drawText(wSnip, colX + s(16.0f), qy, fontPx(11), p.muted);
            y += rh + s(8.0f);
        }
    }

    historyContentH = (y - startY) + s(24.0f);
    window.setView(prevView);
}

void GUIManager::drawEvidenceDrawer(const ThemePalette& p, float mx, float my) {
    drawerHitChipRects.clear();
    if (!drawerOpen) return;

    float dW = getDrawerWidth();
    float dX = static_cast<float>(winW) - dW - s(10.0f);
    float dY = getTopBarH() + s(8.0f);
    float dH = static_cast<float>(winH) - dY - s(12.0f);

    drawRoundedRect(dX, dY, dW, dH, s(14.0f), p.drawerBg, p.border, 1.0f);

    drawText(MyString("Evidence Canvas"), dX + s(16.0f), dY + s(12.0f), fontPx(13), p.text, false, true);
    MyString closeLbl("X");
    float clW = s(26.0f);
    drawerCloseRect = ClickRect(dX + dW - clW - s(12.0f), dY + s(10.0f), clW, s(24.0f));
    drawPill(closeLbl, drawerCloseRect.x, drawerCloseRect.y, drawerCloseRect.h,
             p.surfaceAlt, p.border, p.muted, fontPx(10), s(9.0f));

    // Clean Drawer Tabs
    float tabY = dY + s(42.0f);
    float tabW = (dW - s(36.0f)) * 0.5f;
    const char* dTabs[2] = { "Full Raw Transcript", "Benchmarks & DS" };
    for (int i = 0; i < 2; ++i) {
        ClickRect tr(dX + s(14.0f) + static_cast<float>(i) * (tabW + s(8.0f)), tabY, tabW, s(26.0f));
        drawerTabRects[i] = tr;
        bool act = (drawerTab == i);
        drawRoundedRect(tr.x, tr.y, tr.w, tr.h, s(8.0f),
                        act ? p.surfaceAlt : p.drawerBg,
                        act ? p.borderStrong : p.border, 1.0f);
        drawText(MyString(dTabs[i]), tr.x + s(12.0f), tr.y + s(5.0f), fontPx(11),
                 act ? p.coral : p.muted, false, act);
    }

    float subY = tabY + s(34.0f);
    float bodyTop = (drawerTab == 0) ? (subY + s(54.0f)) : (subY + s(38.0f));
    float bodyH = maxF(120.0f, dY + dH - bodyTop - s(10.0f));

    if (drawerTab == 0) {
        TurnNode* sel = app.getSelectedTurn();
        if (sel && !loadedRawMeetingId.equals(sel->meetingId)) {
            refreshDrawerTranscript(true);
        }

        MyString mInfo = loadedRawMeetingId.isEmpty()
            ? MyString("No meeting loaded")
            : (loadedRawMeetingId + MyString("  (") + fmtInt(fullMeetingTurns.size()) + MyString(" turns)"));
        drawText(mInfo, dX + s(16.0f), subY + s(3.0f), fontPx(11), p.coral, false, true);

        MyString jmpLbl("Jump to Match");
        float jw = measureTextWidth(jmpLbl, fontPx(10)) + s(16.0f);
        drawerJumpMatchRect = ClickRect(dX + dW - jw - s(14.0f), subY, jw, s(22.0f));
        drawPill(jmpLbl, drawerJumpMatchRect.x, drawerJumpMatchRect.y, drawerJumpMatchRect.h,
                 p.surfaceAlt, p.border, p.coral, fontPx(10), s(8.0f));

        const DynamicArray<SearchResult>& results = app.getResults();
        float hx = dX + s(14.0f);
        for (int i = 0; i < minF(4, results.size()); ++i) {
            TurnNode* ht = results[i].turn;
            if (!ht) continue;
            MyString hLbl = MyString("#") + fmtInt(i + 1) + MyString(" ") + ht->meetingId;
            float hw = measureTextWidth(hLbl, fontPx(9)) + s(14.0f);
            if (hx + hw > dX + dW - s(14.0f)) break;
            ClickRect hr(hx, subY + s(26.0f), hw, s(22.0f));
            drawerHitChipRects.pushBack(hr);
            bool act = (i == app.getSelectedResultIdx());
            drawPill(hLbl, hr.x, hr.y, hr.h,
                     act ? p.blueBg : p.surfaceAlt,
                     act ? p.blue : p.border,
                     act ? p.blue : p.muted,
                     fontPx(9), s(7.0f));
            hx += hw + s(5.0f);
        }

        // Continuous transcript lines with left-bar highlight on matches
        sf::View prevView = pushClippedViewport(window, winW, winH, dX, bodyTop, dW, bodyH);

        float y = bodyTop + s(4.0f) - drawerScrollY;
        float startY = y;
        if (fullMeetingTurns.isEmpty()) {
            drawText(MyString("Run a query or select a hit to read the raw transcript."),
                     dX + s(16.0f), y + s(12.0f), fontPx(11), p.muted);
            y += s(40.0f);
        } else {
            float textW = dW - s(40.0f);
            unsigned int bSz = fontPx(12);
            float bLH = static_cast<float>(bSz) * 1.38f;
            int selId = sel ? sel->turnId : -1;

            for (int i = 0; i < fullMeetingTurns.size(); ++i) {
                TurnNode* t = fullMeetingTurns[i];
                MyString wTxt = wrapTextManual(t->text, uiFont, bSz, textW, false);
                float rowH = s(24.0f) + static_cast<float>(countLines(wTxt)) * bLH + s(8.0f);

                if (y + rowH >= bodyTop - s(36.0f) && y <= bodyTop + bodyH + s(36.0f)) {
                    bool isMatch = (t->turnId == selId);
                    bool isNeighbor = (sel && absF(static_cast<float>(t->turnId - selId)) <= 1.1f && !isMatch);

                    if (isMatch || isNeighbor) {
                        sf::RectangleShape bg({dW - s(16.0f), rowH - s(2.0f)});
                        bg.setPosition({dX + s(8.0f), y});
                        bg.setFillColor(isMatch ? p.coralBg : p.surface);
                        window.draw(bg);

                        sf::RectangleShape bar({s(3.0f), rowH - s(2.0f)});
                        bar.setPosition({dX + s(8.0f), y});
                        bar.setFillColor(isMatch ? p.coral : p.blue);
                        window.draw(bar);
                    } else {
                        sf::RectangleShape div({dW - s(32.0f), 1.0f});
                        div.setPosition({dX + s(16.0f), y + rowH - 1.0f});
                        div.setFillColor(p.border);
                        window.draw(div);
                    }

                    MyString hdr = fmtInt(t->turnId) + MyString("  ") + t->timestamp
                        + MyString("  ") + t->speaker + MyString(" [") + t->speakerRole + MyString("]");
                    if (isMatch) hdr.append("  <MATCH>");
                    drawText(hdr, dX + s(18.0f), y + s(4.0f), fontPx(10),
                             isMatch ? p.coral : p.blue, true, isMatch);
                    drawText(wTxt, dX + s(18.0f), y + s(21.0f), bSz, p.text);
                }
                y += rowH;
            }
        }
        drawerContentH = (y - startY) + s(24.0f);
        window.setView(prevView);
    } else {
        MyString runLbl("Run Live Benchmark Suite");
        float rw = measureTextWidth(runLbl, fontPx(11)) + s(20.0f);
        drawerRunBenchRect = ClickRect(dX + s(14.0f), subY, rw, s(26.0f));
        drawPill(runLbl, drawerRunBenchRect.x, drawerRunBenchRect.y, drawerRunBenchRect.h,
                 p.surfaceAlt, p.border, p.green, fontPx(11), s(10.0f));

        sf::View prevView = pushClippedViewport(window, winW, winH, dX, bodyTop, dW, bodyH);

        float y = bodyTop + s(6.0f) - drawerScrollY;
        const CorpusStats& st = app.getStats();
        MyString statsBlock =
            MyString("Corpus Meetings:    ") + fmtInt(st.totalMeetings)
            + MyString("\nTurnNodes (DLL):    ") + fmtInt(st.totalTurns)
            + MyString("\nIndexed Vocab:      ") + fmtInt(st.uniqueVocab)
            + MyString("\nHash Collisions:    ") + fmtInt(st.hashCollisions)
            + MyString("\nGraph Edges:        ") + fmtInt(st.graphEdges)
            + MyString("\nParse + Graph Time: ") + fmtDouble(st.parseTimeMs, 1) + MyString(" ms + ")
            + fmtDouble(st.graphBuildMs, 1) + MyString(" ms\n\nLast Query Timings:\n  Trie MS:   ")
            + fmtDouble(app.getLastTrieMs(), 3) + MyString(" ms\n  Search MS: ")
            + fmtDouble(app.getLastSearchMs(), 3) + MyString(" ms\n  Graph MS:  ")
            + fmtDouble(app.getLastGraphMs(), 3) + MyString(" ms\n  Gemini MS: ")
            + fmtDouble(app.getLastGeminiMs(), 1) + MyString(" ms");

        if (!app.getLastBenchmarkReport().isEmpty()) {
            statsBlock.append("\n\n");
            statsBlock.append(app.getLastBenchmarkReport());
        }

        MyString wBench = wrapTextManual(statsBlock, monoFont, fontPx(11), dW - s(36.0f), false);
        drawText(wBench, dX + s(16.0f), y, fontPx(11), p.text, true);
        drawerContentH = static_cast<float>(countLines(wBench)) * (static_cast<float>(fontPx(11)) * 1.4f) + s(40.0f);
        window.setView(prevView);
    }
    (void)mx;
    (void)my;
}

void GUIManager::drawBottomSearchDock(const ThemePalette& p, float areaX, float areaW, float mx, float my) {
    // Floating rounded search dock anchored across the bottom of the main workspace
    float dockW = minF(s(760.0f), areaW - s(48.0f));
    float dockX = areaX + (areaW - dockW) * 0.5f;
    float dockH = s(50.0f);
    float dockY = getDockY();

    drawRoundedRect(dockX, dockY, dockW, dockH, dockH * 0.5f, p.surface,
                    searchFocused ? p.coral : p.border, searchFocused ? 1.2f : 1.0f);

    MyString teamLbl = selectedTeamMode.equals("AUTO")
        ? MyString("Auto-Detect v")
        : (selectedTeamMode.equals("ALL") ? MyString("All Teams v") : (selectedTeamMode + MyString(" v")));
    unsigned int dSz = fontPx(11);
    float tdW = maxF(s(122.0f), measureTextWidth(teamLbl, dSz) + s(24.0f));
    teamDropRect = ClickRect(dockX + s(7.0f), dockY + s(7.0f), tdW, dockH - s(14.0f));
    drawRoundedRect(teamDropRect.x, teamDropRect.y, teamDropRect.w, teamDropRect.h, (dockH - s(14.0f)) * 0.5f,
                    teamMenuOpen ? p.blueBg : p.surfaceAlt,
                    teamMenuOpen ? p.blue : p.border, 1.0f);
    drawText(teamLbl, teamDropRect.x + s(12.0f), teamDropRect.y + s(9.0f), dSz,
             teamMenuOpen ? p.blue : p.text, false, true);

    float btnD = dockH - s(14.0f);
    sendBtnRect = ClickRect(dockX + dockW - btnD - s(7.0f), dockY + s(7.0f), btnD, btnD);
    bool sendHov = sendBtnRect.contains(mx, my);
    sf::CircleShape sendCirc(btnD * 0.5f);
    sendCirc.setFillColor(sendHov ? p.coral : (darkTheme ? sf::Color(225, 118, 98) : p.coral));
    sendCirc.setPosition({sendBtnRect.x, sendBtnRect.y});
    window.draw(sendCirc);
    float goW = measureTextWidth(MyString(">"), fontPx(14), true, true);
    drawText(MyString(">"), sendBtnRect.x + (btnD - goW) * 0.5f, sendBtnRect.y + s(7.0f),
             fontPx(14), sf::Color::White, true, true);

    float clearSpace = inputBuffer.isEmpty() ? 0.0f : s(28.0f);
    float inX = teamDropRect.x + teamDropRect.w + s(12.0f);
    float inW = sendBtnRect.x - inX - s(12.0f);
    dockInputRect = ClickRect(inX, dockY + s(4.0f), inW, dockH - s(8.0f));

    if (!inputBuffer.isEmpty()) {
        float cSz = s(22.0f);
        dockClearRect = ClickRect(sendBtnRect.x - cSz - s(10.0f), dockY + (dockH - cSz) * 0.5f, cSz, cSz);
        bool cHov = dockClearRect.contains(mx, my);
        drawRoundedRect(dockClearRect.x, dockClearRect.y, cSz, cSz, cSz * 0.5f,
                        p.surfaceAlt, cHov ? p.coral : p.border, 1.0f);
        drawText(MyString("x"), dockClearRect.x + s(7.0f), dockClearRect.y + s(3.0f),
                 fontPx(11), cHov ? p.coral : p.muted, true, true);
    } else {
        dockClearRect = ClickRect();
    }

    bool caretOn = (static_cast<int>(caretTimer * 2.0f) % 2 == 0);
    if (inputBuffer.isEmpty()) {
        if (searchFocused && caretOn) {
            sf::RectangleShape caret({s(2.0f), s(16.0f)});
            caret.setPosition({inX + s(4.0f), dockY + s(16.0f)});
            caret.setFillColor(p.coral);
            window.draw(caret);
        }
        drawText(MyString("Type your question here... (Enter to search, Tab for Trie)"),
                 inX + s(10.0f), dockY + s(16.0f), fontPx(12), p.muted);
    } else {
        MyString vis = inputBuffer;
        float maxTextW = maxF(60.0f, inW - clearSpace - s(16.0f));
        while (vis.length() > 4 && measureTextWidth(vis, fontPx(12)) > maxTextW) {
            vis = vis.substr(1, vis.length() - 1);
        }
        drawText(vis, inX + s(4.0f), dockY + s(16.0f), fontPx(12), p.text);
        if (searchFocused && caretOn) {
            float cx = inX + s(4.0f) + measureTextWidth(vis, fontPx(12)) + s(2.0f);
            sf::RectangleShape caret({s(2.0f), s(16.0f)});
            caret.setPosition({cx, dockY + s(16.0f)});
            caret.setFillColor(p.coral);
            window.draw(caret);
        }
    }
}

void GUIManager::drawPopovers(const ThemePalette& p, float areaX, float areaW, float mx, float my) {
    teamOptionRects.clear();
    suggestionRects.clear();

    float dockY = getDockY();

    if (teamMenuOpen) {
        int cols = 6;
        int rows = (teamOptions.size() + cols - 1) / cols;
        float btnW = s(84.0f);
        float btnH = s(26.0f);
        float gap = s(6.0f);
        float popW = static_cast<float>(cols) * btnW + static_cast<float>(cols - 1) * gap + s(24.0f);
        float popH = s(36.0f) + static_cast<float>(rows) * (btnH + gap) + s(8.0f);
        float popX = clampF(teamDropRect.x, areaX + s(12.0f), areaX + areaW - popW - s(12.0f));
        float popY = dockY - popH - s(8.0f);

        drawRoundedRect(popX, popY, popW, popH, s(12.0f), p.surfaceAlt, p.borderStrong, 1.1f);
        drawText(MyString("O(1) TEAM HASH PARTITION OR CORPUS SCOPE:"),
                 popX + s(12.0f), popY + s(9.0f), fontPx(10), p.blue, false, true);

        for (int i = 0; i < teamOptions.size(); ++i) {
            int col = i % cols;
            int row = i / cols;
            float bx = popX + s(12.0f) + static_cast<float>(col) * (btnW + gap);
            float by = popY + s(30.0f) + static_cast<float>(row) * (btnH + gap);
            ClickRect r(bx, by, btnW, btnH);
            teamOptionRects.pushBack(r);
            bool act = teamOptions[i].equals(selectedTeamMode);
            bool hov = r.contains(mx, my);
            drawRoundedRect(bx, by, btnW, btnH, s(7.0f),
                            act ? p.coralBg : (hov ? p.surface : p.bg),
                            act ? p.coral : p.border, act ? 1.2f : 1.0f);
            drawText(teamOptions[i], bx + s(10.0f), by + s(5.0f), fontPx(10),
                     act ? p.coral : p.text, true, act);
        }
    }

    if (searchFocused && !suggestions.isEmpty() && !teamMenuOpen) {
        float itemH = s(26.0f);
        float popH = s(26.0f) + static_cast<float>(suggestions.size()) * itemH + s(6.0f);
        float popW = minF(s(300.0f), dockInputRect.w);
        float popX = dockInputRect.x;
        float popY = dockY - popH - s(8.0f);

        drawRoundedRect(popX, popY, popW, popH, s(10.0f), p.surfaceAlt, p.borderStrong, 1.1f);
        drawText(MyString("TRIE [Tab]: ") + autocompleteToken,
                 popX + s(12.0f), popY + s(6.0f), fontPx(10), p.muted, false, true);

        for (int i = 0; i < suggestions.size(); ++i) {
            ClickRect sr(popX + s(6.0f), popY + s(24.0f) + static_cast<float>(i) * itemH,
                         popW - s(12.0f), itemH - s(2.0f));
            suggestionRects.pushBack(sr);
            bool active = (i == hoveredSuggestion || sr.contains(mx, my));
            if (active) {
                drawRoundedRect(sr.x, sr.y, sr.w, sr.h, s(6.0f), p.blueBg, p.blue, 1.0f);
            }
            drawText(suggestions[i], sr.x + s(10.0f), sr.y + s(4.0f), fontPx(11),
                     active ? p.blue : p.text, true, active);
        }
    }
}

void GUIManager::renderFrame() {
    if (!dotGridBuiltW || dotGridBuiltW != winW || dotGridBuiltH != winH ||
        dotGridBuiltForDark != darkTheme || absF(dotGridBuiltScale - uiScale) > 0.001f) {
        rebuildDotGrid();
    }

    ThemePalette p = getPalette();
    window.clear(p.bg);
    if (dotGridVerts.getVertexCount() > 0) {
        window.draw(dotGridVerts);
    }

    sf::Vector2i mp = sf::Mouse::getPosition(window);
    sf::Vector2f mpos = window.mapPixelToCoords(mp);
    float mx = mpos.x;
    float my = mpos.y;

    float areaX = 0.0f;
    float areaW = getMainAreaWidth();

    drawTopNavBar(p, mx, my);

    if (activeView == 0) {
        if (heroMode) drawHeroBento(p, areaX, areaW, mx, my);
        else drawSearchConversation(p, areaX, areaW, mx, my);
    } else if (activeView == 1) {
        drawBriefingMode(p, areaX, areaW, mx, my);
    } else if (activeView == 2) {
        drawGraphExplorerMode(p, areaX, areaW, mx, my);
    } else {
        drawHistoryMode(p, areaX, areaW, mx, my);
    }

    drawBottomSearchDock(p, areaX, areaW, mx, my);
    drawEvidenceDrawer(p, mx, my);
    drawPopovers(p, areaX, areaW, mx, my);

    if (toastTimer > 0.0f && !toastMessage.isEmpty()) {
        unsigned int tSz = fontPx(11);
        float tw = measureTextWidth(toastMessage, tSz) + s(26.0f);
        float tx = areaX + (areaW - tw) * 0.5f;
        float ty = getTopBarH() + s(12.0f);
        drawRoundedRect(tx, ty, tw, s(26.0f), s(13.0f), p.surfaceAlt, p.coral, 1.1f);
        drawText(toastMessage, tx + s(13.0f), ty + s(5.0f), tSz, p.text, false, true);
    }

    window.display();
}

void GUIManager::handleMouseClick(float mx, float my, bool isRightClick) {
    if (teamMenuOpen) {
        for (int i = 0; i < teamOptionRects.size(); ++i) {
            if (teamOptionRects[i].contains(mx, my)) {
                selectedTeamMode = teamOptions[i];
                teamMenuOpen = false;
                if (!heroMode && activeView == 0) {
                    app.setTeamFilter(selectedTeamMode, true);
                }
                return;
            }
        }
        if (!teamDropRect.contains(mx, my)) teamMenuOpen = false;
    }

    if (activeView == 1 && briefTeamMenuOpen) {
        const DynamicArray<MyString>& allTeams = app.getTeams();
        for (int i = 0; i < briefTeamRects.size() && i < allTeams.size(); ++i) {
            if (briefTeamRects[i].contains(mx, my)) {
                briefTeamMenuOpen = false;
                briefScrollY = 0.0f;
                app.generateTeamPreBrief(allTeams[i], true);
                return;
            }
        }
        if (!briefTeamDropRect.contains(mx, my)) briefTeamMenuOpen = false;
    }

    if (!suggestionRects.isEmpty()) {
        for (int i = 0; i < suggestionRects.size(); ++i) {
            if (suggestionRects[i].contains(mx, my)) {
                applySuggestion(i);
                return;
            }
        }
    }

    if (logoHomeRect.contains(mx, my)) {
        activeView = 0;
        heroMode = true;
        return;
    }
    for (int i = 0; i < 4; ++i) {
        if (modeTabRects[i].contains(mx, my)) {
            activeView = i;
            briefTeamMenuOpen = false;
            if (i == 1 && app.getBriefTeamId().isEmpty()) {
                app.generateTeamPreBrief(MyString("TS3012"), true);
            }
            return;
        }
    }
    if (zoomMinusRect.contains(mx, my)) { adjustZoom(-0.10f); return; }
    if (zoomPlusRect.contains(mx, my)) { adjustZoom(0.10f); return; }
    if (geminiSwitchRect.contains(mx, my)) {
        app.setGeminiEnabled(!app.isGeminiEnabled(), true);
        if (activeView == 1 && !app.getBriefTeamId().isEmpty()) {
            app.generateTeamPreBrief(app.getBriefTeamId(), true);
        }
        return;
    }
    if (quarantinePillRect.contains(mx, my)) {
        app.setQuarantineTS3012d(!app.isQuarantineEnabled(), true);
        return;
    }
    if (themePillRect.contains(mx, my)) {
        darkTheme = !darkTheme;
        rebuildDotGrid();
        return;
    }
    if (canvasPillRect.contains(mx, my)) {
        drawerOpen = !drawerOpen;
        if (drawerOpen) refreshDrawerTranscript(true);
        return;
    }

    if (teamDropRect.contains(mx, my)) {
        teamMenuOpen = !teamMenuOpen;
        return;
    }
    if (sendBtnRect.contains(mx, my)) {
        triggerSearch(inputBuffer, selectedTeamMode, false, true);
        return;
    }
    if (!inputBuffer.isEmpty() && dockClearRect.contains(mx, my)) {
        inputBuffer.clear();
        suggestions.clear();
        hoveredSuggestion = -1;
        searchFocused = true;
        caretTimer = 0.0f;
        return;
    }
    if (dockInputRect.contains(mx, my)) {
        searchFocused = true;
        caretTimer = 0.0f;
        window.requestFocus();
        return;
    }

    if (drawerOpen) {
        float dX = static_cast<float>(winW) - getDrawerWidth() - s(10.0f);
        if (mx >= dX) {
            if (drawerCloseRect.contains(mx, my)) { drawerOpen = false; return; }
            for (int i = 0; i < 2; ++i) {
                if (drawerTabRects[i].contains(mx, my)) {
                    drawerTab = i;
                    drawerScrollY = 0.0f;
                    return;
                }
            }
            if (drawerTab == 0) {
                if (drawerJumpMatchRect.contains(mx, my)) {
                    lastCenteredTurnId = -1;
                    refreshDrawerTranscript(true);
                    return;
                }
                for (int i = 0; i < drawerHitChipRects.size(); ++i) {
                    if (drawerHitChipRects[i].contains(mx, my)) {
                        app.selectResult(i);
                        refreshDrawerTranscript(true);
                        return;
                    }
                }
            } else if (drawerTab == 1 && drawerRunBenchRect.contains(mx, my)) {
                MyString rep;
                app.runAndSaveBenchmarks(MyString("data/benchmark_log.txt"), rep);
                toastMessage = "Benchmarks saved to data/benchmark_log.txt";
                toastTimer = 2.5f;
                return;
            }
            return;
        }
    }

    if (activeView == 0) {
        if (heroMode) {
            const float zScales[3] = { 1.00f, 1.15f, 1.25f };
            for (int zi = 0; zi < 3; ++zi) {
                if (zoomPresetRects[zi].contains(mx, my)) {
                    uiScale = zScales[zi];
                    rebuildDotGrid();
                    toastMessage = MyString("Global Zoom: ") + fmtInt(static_cast<int>(uiScale * 100.0f + 0.5f)) + MyString("%");
                    toastTimer = 1.6f;
                    return;
                }
            }
            const DynamicArray<PresetQuery>& presets = app.getPresets();
            for (int i = 0; i < bentoCardRects.size() && i < presets.size(); ++i) {
                if (bentoCardRects[i].contains(mx, my)) {
                    triggerSearch(presets[i].query, presets[i].teamFilter, false, true);
                    return;
                }
            }
            for (int i = 0; i < extraPresetRects.size() && (i + 4) < presets.size(); ++i) {
                if (extraPresetRects[i].contains(mx, my)) {
                    triggerSearch(presets[i + 4].query, presets[i + 4].teamFilter, false, true);
                    return;
                }
            }
        } else {
            if (homePillRect.contains(mx, my)) { heroMode = true; return; }
            if (backPillRect.contains(mx, my)) {
                if (app.goBack(true)) {
                    inputBuffer = app.getCurrentQuery();
                    refreshDrawerTranscript(true);
                }
                return;
            }
            if (forwardPillRect.contains(mx, my)) {
                if (app.goForward(true)) {
                    inputBuffer = app.getCurrentQuery();
                    refreshDrawerTranscript(true);
                }
                return;
            }
            if (openGraphBtnRect.contains(mx, my)) { activeView = 2; return; }
            if (openBriefBtnRect.contains(mx, my)) {
                MyString bTeam = app.getEffectiveTeamFilter();
                if (bTeam.equals("ALL") || bTeam.equals("AUTO") || bTeam.isEmpty()) bTeam = "TS3012";
                app.generateTeamPreBrief(bTeam, true);
                activeView = 1;
                return;
            }
            if (traceToggleRect.contains(mx, my)) { traceExpanded = !traceExpanded; return; }
            if (listenBtnRect.contains(mx, my)) { app.speakText(app.getSummaryText()); return; }
            if (stopVoiceBtnRect.contains(mx, my)) { app.stopSpeaking(); return; }
            if (openCanvasBtnRect.contains(mx, my)) {
                drawerOpen = true;
                drawerTab = 0;
                refreshDrawerTranscript(true);
                return;
            }
            if (toggleAllResultsRect.contains(mx, my)) {
                showAllRawResults = !showAllRawResults;
                return;
            }
            for (int i = 0; i < citationPillRects.size(); ++i) {
                if (citationPillRects[i].contains(mx, my)) {
                    app.selectResult(i);
                    drawerOpen = true;
                    drawerTab = 0;
                    refreshDrawerTranscript(true);
                    return;
                }
            }
            for (int i = 0; i < rawResultCardRects.size(); ++i) {
                if (rawResultCardRects[i].contains(mx, my)) {
                    app.selectResult(i);
                    drawerOpen = true;
                    drawerTab = 0;
                    refreshDrawerTranscript(true);
                    return;
                }
            }
        }
    } else if (activeView == 1) {
        if (briefTeamDropRect.contains(mx, my)) {
            briefTeamMenuOpen = !briefTeamMenuOpen;
            return;
        }
        if (briefGenBtnRect.contains(mx, my)) {
            MyString bt = app.getBriefTeamId().isEmpty() ? MyString("TS3012") : app.getBriefTeamId();
            app.generateTeamPreBrief(bt, true);
            return;
        }
        if (briefListenBtnRect.contains(mx, my)) { app.speakText(app.getBriefText()); return; }
        if (briefStopBtnRect.contains(mx, my)) { app.stopSpeaking(); return; }

        const DynamicArray<TurnNode*>& evTurns = app.getBriefEvidenceTurns();
        for (int i = 0; i < briefEvidenceRects.size() && i < evTurns.size(); ++i) {
            if (briefEvidenceRects[i].contains(mx, my) && evTurns[i]) {
                app.jumpToMeeting(evTurns[i]->meetingIdx);
                loadedRawMeetingId = evTurns[i]->meetingId;
                app.getFullMeetingTurns(loadedRawMeetingId, fullMeetingTurns);
                drawerOpen = true;
                drawerTab = 0;
                return;
            }
        }
    } else if (activeView == 2) {
        for (int i = 0; i < graphExplorerNodeRects.size(); ++i) {
            if (graphExplorerNodeRects[i].contains(mx, my)) {
                int mIdx = graphExplorerNodeIds[i];
                if (isRightClick) app.setCustomGraphTarget(mIdx);
                else {
                    app.jumpToMeeting(mIdx);
                    refreshDrawerTranscript(true);
                }
                return;
            }
        }
        for (int i = 0; i < graphSidebarRecRects.size(); ++i) {
            if (graphSidebarRecRects[i].contains(mx, my)) {
                int mIdx = graphSidebarRecIds[i];
                if (isRightClick) app.setCustomGraphTarget(mIdx);
                else {
                    app.jumpToMeeting(mIdx);
                    refreshDrawerTranscript(true);
                }
                return;
            }
        }
        for (int i = 0; i < graphMeetingChipRects.size(); ++i) {
            if (graphMeetingChipRects[i].contains(mx, my)) {
                app.jumpToMeeting(graphMeetingChipIds[i]);
                refreshDrawerTranscript(true);
                return;
            }
        }
    } else if (activeView == 3) {
        if (histUndoRect.contains(mx, my)) {
            if (app.goBack(true)) {
                inputBuffer = app.getCurrentQuery();
                activeView = 0;
                heroMode = false;
                refreshDrawerTranscript(true);
            }
            return;
        }
        if (histRedoRect.contains(mx, my)) {
            if (app.goForward(true)) {
                inputBuffer = app.getCurrentQuery();
                activeView = 0;
                heroMode = false;
                refreshDrawerTranscript(true);
            }
            return;
        }
        if (histClearRect.contains(mx, my)) {
            app.clearAllHistory();
            historyScrollY = 0.0f;
            return;
        }
        for (int i = 0; i < histRowRects.size() && i < cachedHistoryRecords.size(); ++i) {
            if (histRowRects[i].contains(mx, my)) {
                const HistoryRecord& rec = cachedHistoryRecords[i];
                app.replayHistoryRecord(rec, true);
                if (rec.mode.equals("BRIEF")) {
                    activeView = 1;
                    briefScrollY = 0.0f;
                } else {
                    inputBuffer = app.getCurrentQuery();
                    activeView = 0;
                    heroMode = false;
                    refreshDrawerTranscript(true);
                }
                return;
            }
        }
    }
}

void GUIManager::handleMouseScroll(float mx, float my, float delta) {
    bool ctrlHeld = sf::Keyboard::isKeyPressed(sf::Keyboard::Key::LControl) ||
                    sf::Keyboard::isKeyPressed(sf::Keyboard::Key::RControl);
    if (ctrlHeld) {
        adjustZoom(delta > 0.0f ? 0.05f : -0.05f);
        return;
    }

    float step = -delta * s(36.0f);
    float dX = static_cast<float>(winW) - getDrawerWidth() - s(10.0f);
    float topBar = getTopBarH();
    float dockY = getDockY();

    if (drawerOpen && mx >= dX && my >= topBar + s(50.0f)) {
        float dViewH = static_cast<float>(winH) - topBar - s(165.0f);
        drawerScrollY = clampF(drawerScrollY + step, 0.0f, maxF(0.0f, drawerContentH - dViewH));
        return;
    }

    if (my >= topBar && my <= dockY - s(6.0f)) {
        if (activeView == 0 && !heroMode) {
            float mViewH = dockY - topBar - s(52.0f);
            mainScrollY = clampF(mainScrollY + step, 0.0f, maxF(0.0f, mainContentH - mViewH));
        } else if (activeView == 1) {
            float bViewH = dockY - topBar - s(14.0f);
            briefScrollY = clampF(briefScrollY + step, 0.0f, maxF(0.0f, briefContentH - bViewH));
        } else if (activeView == 3) {
            float hViewH = dockY - topBar - s(104.0f);
            historyScrollY = clampF(historyScrollY + step, 0.0f, maxF(0.0f, historyContentH - hViewH));
        }
    }
}

void GUIManager::handleEvents() {
    while (const auto event = window.pollEvent()) {
        if (event->is<sf::Event::Closed>()) {
            window.close();
            continue;
        }

        if (const auto* resEvt = event->getIf<sf::Event::Resized>()) {
            winW = (resEvt->size.x < 980u) ? 980u : resEvt->size.x;
            winH = (resEvt->size.y < 680u) ? 680u : resEvt->size.y;
            sf::View crispView(sf::FloatRect(
                {0.0f, 0.0f},
                {static_cast<float>(winW), static_cast<float>(winH)}
            ));
            window.setView(crispView);
            rebuildDotGrid();
            continue;
        }

        if (event->is<sf::Event::FocusGained>()) {
            searchFocused = true;
            caretTimer = 0.0f;
            continue;
        }

        if (const auto* textEvt = event->getIf<sf::Event::TextEntered>()) {
            searchFocused = true;
            caretTimer = 0.0f;
            uint32_t uc = textEvt->unicode;
            if (uc == 8 || uc == 127) {
                if (!inputBuffer.isEmpty()) {
                    inputBuffer.popBack();
                    app.getAutocomplete(inputBuffer, suggestions, autocompleteToken);
                    hoveredSuggestion = -1;
                }
            } else if (uc >= 32 && uc <= 126) {
                teamMenuOpen = false;
                briefTeamMenuOpen = false;
                inputBuffer.pushBack(static_cast<char>(uc));
                app.getAutocomplete(inputBuffer, suggestions, autocompleteToken);
                hoveredSuggestion = -1;
            }
            continue;
        }

        if (const auto* keyEvt = event->getIf<sf::Event::KeyPressed>()) {
            caretTimer = 0.0f;
            if (keyEvt->control && keyEvt->code == sf::Keyboard::Key::V) {
                searchFocused = true;
                sf::String clip = sf::Clipboard::getString();
                for (std::size_t ci = 0; ci < clip.getSize(); ++ci) {
                    char32_t cp = clip[ci];
                    if (cp >= 32 && cp <= 126) inputBuffer.pushBack(static_cast<char>(cp));
                    else if (cp == '\n' || cp == '\r' || cp == '\t') inputBuffer.pushBack(' ');
                }
                app.getAutocomplete(inputBuffer, suggestions, autocompleteToken);
                hoveredSuggestion = -1;
            } else if (keyEvt->control && (keyEvt->code == sf::Keyboard::Key::Backspace ||
                                           keyEvt->code == sf::Keyboard::Key::L ||
                                           keyEvt->code == sf::Keyboard::Key::K)) {
                searchFocused = true;
                inputBuffer.clear();
                suggestions.clear();
                hoveredSuggestion = -1;
            } else if (keyEvt->control && keyEvt->code == sf::Keyboard::Key::Equal) {
                adjustZoom(0.10f);
            } else if (keyEvt->control && keyEvt->code == sf::Keyboard::Key::Hyphen) {
                adjustZoom(-0.10f);
            } else if (keyEvt->code == sf::Keyboard::Key::Enter) {
                if (hoveredSuggestion >= 0 && hoveredSuggestion < suggestions.size()) {
                    applySuggestion(hoveredSuggestion);
                } else {
                    triggerSearch(inputBuffer, selectedTeamMode, false, true);
                }
            } else if (keyEvt->code == sf::Keyboard::Key::Tab) {
                if (!suggestions.isEmpty()) {
                    applySuggestion((hoveredSuggestion >= 0) ? hoveredSuggestion : 0);
                }
            } else if (keyEvt->code == sf::Keyboard::Key::Down) {
                if (!suggestions.isEmpty()) hoveredSuggestion = (hoveredSuggestion + 1) % suggestions.size();
            } else if (keyEvt->code == sf::Keyboard::Key::Up) {
                if (!suggestions.isEmpty()) {
                    hoveredSuggestion = (hoveredSuggestion <= 0) ? (suggestions.size() - 1) : (hoveredSuggestion - 1);
                }
            } else if (keyEvt->code == sf::Keyboard::Key::Escape) {
                suggestions.clear();
                teamMenuOpen = false;
                briefTeamMenuOpen = false;
                hoveredSuggestion = -1;
            } else if (keyEvt->code == sf::Keyboard::Key::F12) {
                if (captureScreenshot(MyString("docs/gui_screenshot.png"))) {
                    toastMessage = "Saved docs/gui_screenshot.png";
                    toastTimer = 2.5f;
                }
            }
            continue;
        }

        if (const auto* mouseEvt = event->getIf<sf::Event::MouseButtonPressed>()) {
            if (mouseEvt->button == sf::Mouse::Button::Left ||
                mouseEvt->button == sf::Mouse::Button::Right) {
                sf::Vector2f pos = window.mapPixelToCoords(mouseEvt->position);
                handleMouseClick(pos.x, pos.y, mouseEvt->button == sf::Mouse::Button::Right);
            }
            continue;
        }

        if (const auto* wheelEvt = event->getIf<sf::Event::MouseWheelScrolled>()) {
            sf::Vector2f pos = window.mapPixelToCoords(wheelEvt->position);
            handleMouseScroll(pos.x, pos.y, wheelEvt->delta);
            continue;
        }
    }
}

void GUIManager::setCaptureState(int viewMode, bool isHero, bool isDark, bool isDrawerOpen, int drawerTabIdx) {
    activeView = viewMode;
    heroMode = isHero;
    darkTheme = isDark;
    drawerOpen = isDrawerOpen;
    drawerTab = drawerTabIdx;
    teamMenuOpen = false;
    briefTeamMenuOpen = false;
    mainScrollY = 0.0f;
    briefScrollY = 0.0f;
    drawerScrollY = 0.0f;
    historyScrollY = 0.0f;
    geminiAnim = app.isGeminiEnabled() ? 1.0f : 0.0f;
    if (!isHero) {
        inputBuffer = app.getCurrentQuery();
        refreshDrawerTranscript(true);
    }
}

bool GUIManager::captureScreenshot(const MyString& outputPath) {
    renderFrame();
    sf::Texture tex(window.getSize());
    tex.update(window);
    sf::Image img = tex.copyToImage();
    return img.saveToFile(outputPath.c_str());
}

void GUIManager::run() {
    sf::Clock frameClock;
    while (window.isOpen()) {
        float dt = frameClock.restart().asSeconds();
        caretTimer += dt;
        if (caretTimer > 120.0f) caretTimer -= 120.0f;
        if (toastTimer > 0.0f) {
            toastTimer -= dt;
            if (toastTimer < 0.0f) toastTimer = 0.0f;
        }

        float targetGem = app.isGeminiEnabled() ? 1.0f : 0.0f;
        float diff = targetGem - geminiAnim;
        if (absF(diff) < 0.004f) {
            geminiAnim = targetGem;
        } else {
            geminiAnim += diff * minF(1.0f, dt * 14.0f);
        }

        app.update();
        handleEvents();
        renderFrame();
    }
}
