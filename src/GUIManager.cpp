#include "GUIManager.h"
#include <cmath>
#include <cstddef>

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

float snapPx(float v) { return std::floor(v + 0.5f); }
float clampF(float v, float lo, float hi) { return (v < lo) ? lo : ((v > hi) ? hi : v); }
float minF(float a, float b) { return (a < b) ? a : b; }
float maxF(float a, float b) { return (a > b) ? a : b; }
float absF(float v) { return (v < 0.0f) ? -v : v; }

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
    if (bot <= top) return ClickRect();
    return ClickRect(r.x, top, r.w, bot - top);
}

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

void GUIManager::enableWindowsDpiAwareness() {
    HMODULE user32 = LoadLibraryA("user32.dll");
    if (user32) {
        typedef BOOL(WINAPI* SetDpiCtxFn)(void*);
        SetDpiCtxFn fn = reinterpret_cast<SetDpiCtxFn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"))
        );
        if (fn && fn(reinterpret_cast<void*>(static_cast<long long>(-4)))) {
            FreeLibrary(user32);
            return;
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
      geminiAnim(controller.isGeminiEnabled() ? 1.0f : 0.0f),
      inputBuffer(""),
      selectedTeamMode("AUTO"),
      searchFocused(true),
      teamMenuOpen(false),
      suggestions(8),
      autocompleteToken(""),
      hoveredSuggestion(-1),
      hitsScrollY(0.0f),
      hitsContentH(0.0f),
      hitsViewTop(0.0f),
      hitsViewBottom(0.0f),
      hitsSplitX(0.0f),
      ctxScrollY(0.0f),
      ctxContentH(0.0f),
      toastMessage(""),
      toastTimer(0.0f),
      caretTimer(0.0f),
      dotGridVerts(sf::PrimitiveType::Points),
      dotGridBuiltW(0),
      dotGridBuiltH(0),
      presetChipRects(12),
      teamOptionRects(16),
      teamOptions(16),
      suggestionRects(8),
      hitCardRects(16),
      graphNodeRects(24),
      graphNodeIds(24),
      graphRecRects(16),
      graphRecIds(16),
      graphTeamChipRects(8),
      graphTeamChipIds(8),
      hoveredGraphNodeIdx(-1) {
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
    p.bg           = sf::Color(246, 244, 239);
    p.dotGrid      = sf::Color(214, 210, 200);
    p.surface      = sf::Color(255, 255, 255);
    p.surfaceAlt   = sf::Color(240, 238, 232);
    p.border       = sf::Color(223, 219, 210);
    p.borderStrong = sf::Color(186, 181, 170);
    p.text         = sf::Color(24, 27, 34);
    p.muted        = sf::Color(100, 108, 122);
    p.coral        = sf::Color(224, 79, 51);
    p.coralBg      = sf::Color(254, 241, 237);
    p.blue         = sf::Color(37, 99, 235);
    p.blueBg       = sf::Color(239, 245, 255);
    p.green        = sf::Color(22, 138, 86);
    p.greenBg      = sf::Color(236, 250, 243);
    p.amber        = sf::Color(186, 117, 14);
    p.amberBg      = sf::Color(254, 248, 232);
    p.red          = sf::Color(208, 52, 62);
    p.shadow       = sf::Color(24, 27, 34, 16);
    return p;
}

void GUIManager::rebuildDotGrid() {
    ThemePalette p = getPalette();
    const int step = 28;
    const int offset = step / 2;
    int cols = static_cast<int>(winW) / step + 2;
    int rows = static_cast<int>(winH) / step + 2;
    dotGridVerts.setPrimitiveType(sf::PrimitiveType::Points);
    dotGridVerts.resize(static_cast<std::size_t>(cols * rows));
    int idx = 0;
    for (int y = offset; y < static_cast<int>(winH); y += step) {
        for (int x = offset; x < static_cast<int>(winW); x += step) {
            dotGridVerts[idx].position = {static_cast<float>(x), static_cast<float>(y)};
            dotGridVerts[idx].color = p.dotGrid;
            ++idx;
        }
    }
    dotGridVerts.resize(static_cast<std::size_t>(idx));
    dotGridBuiltW = winW;
    dotGridBuiltH = winH;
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
        "AI Search & Meeting Memory Engine — Clean Textbook Edition",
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

    window.setView(sf::View(sf::FloatRect({0.0f, 0.0f}, {static_cast<float>(winW), static_cast<float>(winH)})));
    rebuildDotGrid();
    return true;
}

void GUIManager::drawRoundedRect(float x, float y, float w, float h, float radius,
                                 sf::Color fill, sf::Color outline, float thickness) {
    if (w <= 0.0f || h <= 0.0f) return;
    float r = clampF(radius, 1.0f, minF(w * 0.5f, h * 0.5f));
    const int segs = 7;
    sf::ConvexShape shape(static_cast<std::size_t>(segs * 4));
    const double PI = 3.14159265358979323846;

    float sx = snapPx(x), sy = snapPx(y), sw = snapPx(w), sh = snapPx(h);
    float cx[4] = { sx + sw - r, sx + sw - r, sx + r, sx + r };
    float cy[4] = { sy + r,      sy + sh - r, sy + sh - r, sy + r };
    double startA[4] = { -PI / 2.0, 0.0, PI / 2.0, PI };

    int ptIdx = 0;
    for (int corner = 0; corner < 4; ++corner) {
        for (int k = 0; k < segs; ++k) {
            double ang = startA[corner] + (PI / 2.0) * static_cast<double>(k) / static_cast<double>(segs - 1);
            shape.setPoint(static_cast<std::size_t>(ptIdx++), {
                cx[corner] + r * static_cast<float>(std::cos(ang)),
                cy[corner] + r * static_cast<float>(std::sin(ang))
            });
        }
    }
    shape.setFillColor(fill);
    shape.setOutlineColor(outline);
    shape.setOutlineThickness(thickness);
    window.draw(shape);
}

void GUIManager::drawElevatedCard(float x, float y, float w, float h, float radius,
                                  sf::Color fill, sf::Color outline, float thickness) {
    drawRoundedRect(x, y + 4.0f, w, h, radius, sf::Color(24, 27, 34, 8), sf::Color::Transparent, 0.0f);
    drawRoundedRect(x, y + 2.0f, w, h, radius, sf::Color(24, 27, 34, 15), sf::Color::Transparent, 0.0f);
    drawRoundedRect(x, y, w, h, radius, fill, outline, thickness);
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
    float dotSpace = withDot ? 12.0f : 0.0f;
    float w = tw + padX * 2.0f + dotSpace;
    drawRoundedRect(x, y, w, h, h * 0.5f, bg, outline, 1.0f);

    float tx = x + padX;
    if (withDot) {
        float dr = 3.5f;
        sf::CircleShape dot(dr);
        dot.setFillColor(dotCol);
        dot.setPosition({snapPx(x + padX), snapPx(y + (h - dr * 2.0f) * 0.5f)});
        window.draw(dot);
        tx += 12.0f;
    }
    float ty = y + (h - static_cast<float>(fontSize) * 1.25f) * 0.5f;
    drawText(label, tx, ty, fontSize, fg, false, false);
}

void GUIManager::drawCrispVectorLogo(float x, float y, float size) {
    ThemePalette p = getPalette();
    drawElevatedCard(x, y, size, size, size * 0.24f, p.surface, p.borderStrong, 1.1f);

    float x1 = x + size * 0.28f, y1 = y + size * 0.68f;
    float x2 = x + size * 0.50f, y2 = y + size * 0.28f;
    float x3 = x + size * 0.74f, y3 = y + size * 0.62f;

    sf::Vertex lines[6] = {
        {{x1, y1}, p.borderStrong}, {{x2, y2}, p.borderStrong},
        {{x2, y2}, p.borderStrong}, {{x3, y3}, p.borderStrong},
        {{x1, y1}, p.borderStrong}, {{x3, y3}, p.borderStrong}
    };
    window.draw(lines, 6, sf::PrimitiveType::Lines);

    float nr = size * 0.12f;
    auto drawNode = [&](float nx, float ny, float rad, sf::Color col) {
        sf::CircleShape c(rad);
        c.setFillColor(col);
        c.setPosition({nx - rad, ny - rad});
        window.draw(c);
        float hr = rad * 0.36f;
        sf::CircleShape h(hr);
        h.setFillColor(sf::Color(255, 255, 255, 210));
        h.setPosition({nx - rad * 0.45f, ny - rad * 0.45f});
        window.draw(h);
    };
    drawNode(x1, y1, nr, p.blue);
    drawNode(x2, y2, nr * 1.12f, p.coral);
    drawNode(x3, y3, nr, p.green);
}

MyString GUIManager::wrapTextManual(const MyString& text, const sf::Font& f,
                                    unsigned int charSize, float maxWidth, bool bold) const {
    if (text.isEmpty() || maxWidth < 36.0f) return text;
    MyString out, line, word;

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

void GUIManager::applySuggestion(int idx) {
    if (idx < 0 || idx >= suggestions.size()) return;
    MyString chosen = suggestions[idx];
    int cut = inputBuffer.length();
    while (cut > 0 && myIsAlphaNum(inputBuffer[cut - 1])) --cut;
    inputBuffer = inputBuffer.substr(0, cut);
    inputBuffer.append(chosen);
    inputBuffer.pushBack(' ');
    suggestions.clear();
    hoveredSuggestion = -1;
}

void GUIManager::triggerSearch(const MyString& query, const MyString& teamMode, bool asyncLlm) {
    MyString trimmed = query.trim();
    if (trimmed.isEmpty()) {
        toastMessage = "Type a query or click a starter query chip.";
        toastTimer = 2.0f;
        return;
    }
    inputBuffer = trimmed;
    selectedTeamMode = teamMode;
    suggestions.clear();
    teamMenuOpen = false;
    hoveredSuggestion = -1;
    activeView = 0;
    hitsScrollY = 0.0f;
    ctxScrollY = 0.0f;
    app.executeSearch(trimmed, teamMode, true, asyncLlm);
}

void GUIManager::drawTopNavBar(const ThemePalette& p, float mx, float my) {
    const float barH = 56.0f;
    float winWf = static_cast<float>(winW);

    sf::RectangleShape barBg({winWf, barH});
    barBg.setPosition({0.0f, 0.0f});
    barBg.setFillColor(sf::Color(255, 255, 255, 248));
    window.draw(barBg);

    sf::RectangleShape barLine({winWf, 1.0f});
    barLine.setPosition({0.0f, barH});
    barLine.setFillColor(p.border);
    window.draw(barLine);

    sf::RectangleShape barShade({winWf, 3.0f});
    barShade.setPosition({0.0f, barH + 1.0f});
    barShade.setFillColor(sf::Color(24, 27, 34, 9));
    window.draw(barShade);

    // Left: Logo + Title + Subtitle + Corpus Badge
    float padX = 18.0f;
    float logoSz = 26.0f;
    drawCrispVectorLogo(padX, (barH - logoSz) * 0.5f, logoSz);

    float brandX = padX + logoSz + 10.0f;
    float brandW = measureTextWidth(MyString("AI SEARCH"), 14, false, true);
    drawText(MyString("AI SEARCH"), brandX, 19.0f, 14, p.text, false, true);
    float brandRight = brandX + brandW;

    if (winWf >= 1160.0f) {
        MyString sub("CLEAN TEXTBOOK EDITION");
        float subW = measureTextWidth(sub, 10);
        drawText(sub, brandRight + 10.0f, 22.0f, 10, p.muted);
        brandRight += 10.0f + subW;
    }

    const CorpusStats& st = app.getStats();
    MyString badge = fmtInt(st.totalMeetings) + MyString(" Meetings | ") + fmtInt(app.getTeams().size()) + MyString(" Teams");
    float badgeW = measureTextWidth(badge, 10) + 18.0f;
    float badgeX = brandRight + 12.0f;
    drawPill(badge, badgeX, 16.0f, 24.0f, p.blueBg, p.border, p.blue, 10, 9.0f);
    logoRect = ClickRect(padX - 4.0f, 10.0f, (badgeX + badgeW) - padX + 8.0f, 36.0f);

    // Center: Exactly 2 Tabs (Search | Graph)
    const char* tabLabels[2] = { "Search", "Graph" };
    float tabW[2] = {
        measureTextWidth(MyString(tabLabels[0]), 12, false, activeView == 0) + 32.0f,
        measureTextWidth(MyString(tabLabels[1]), 12, false, activeView == 1) + 32.0f
    };
    float totalTabsW = tabW[0] + tabW[1] + 8.0f;
    float tabX = maxF(badgeX + badgeW + 18.0f, (winWf - totalTabsW) * 0.5f);
    float tabY = 13.0f;
    float tabH = 30.0f;

    for (int i = 0; i < 2; ++i) {
        ClickRect r(tabX, tabY, tabW[i], tabH);
        tabRects[i] = r;
        bool active = (activeView == i);
        bool hov = r.contains(mx, my);
        if (active || hov) {
            drawRoundedRect(r.x, r.y, r.w, r.h, tabH * 0.5f,
                            active ? p.coralBg : p.surfaceAlt,
                            active ? p.coral : p.border, active ? 1.2f : 1.0f);
        }
        drawText(MyString(tabLabels[i]), r.x + 16.0f, r.y + 7.0f, 12,
                 active ? p.coral : (hov ? p.text : p.muted), false, active);
        tabX += tabW[i] + 8.0f;
    }

    // Right: Smooth 60-FPS Gemini ON/OFF Switch
    MyString gLbl = app.isSummaryPending()
        ? MyString("Syncing...")
        : (app.isGeminiEnabled() ? MyString("Gemini ON") : MyString("Gemini OFF"));
    float trackW = 32.0f, trackH = 16.0f;
    float gTextW = measureTextWidth(MyString("Gemini OFF"), 11);
    float gW = trackW + gTextW + 28.0f;
    float gx = winWf - 18.0f - gW;
    float gy = 13.0f;
    geminiSwitchRect = ClickRect(gx, gy, gW, 30.0f);

    drawRoundedRect(gx, gy, gW, 30.0f, 15.0f, app.isGeminiEnabled() ? p.greenBg : p.surfaceAlt,
                    lerpColor(p.border, p.green, geminiAnim * 0.75f), 1.0f);
    float tx = gx + 8.0f;
    float ty = gy + (30.0f - trackH) * 0.5f;
    sf::Color trackFill = lerpColor(sf::Color(198, 203, 212), p.green, geminiAnim);
    drawRoundedRect(tx, ty, trackW, trackH, trackH * 0.5f, trackFill, trackFill, 0.0f);

    float knobR = (trackH - 4.0f) * 0.5f;
    float knobX = (tx + 2.0f) + (trackW - 4.0f - knobR * 2.0f) * geminiAnim;
    sf::CircleShape knob(knobR);
    knob.setFillColor(sf::Color::White);
    knob.setOutlineColor(sf::Color(24, 27, 34, 28));
    knob.setOutlineThickness(0.8f);
    knob.setPosition({snapPx(knobX), snapPx(ty + 2.0f)});
    window.draw(knob);

    drawText(gLbl, tx + trackW + 8.0f, gy + 8.0f, 11, app.isGeminiEnabled() ? p.green : p.muted, false, app.isGeminiEnabled());
}

void GUIManager::drawSynthesisCard(const ThemePalette& p, float x, float y, float w,
                                   float mx, float my, float& outNextY) {
    bool hasQuery = !app.getCurrentQuery().isEmpty();
    const SearchDiagnostics& diag = app.getDiagnostics();
    double totalMs = app.getLastTrieMs() + app.getLastSearchMs() + app.getLastGraphMs();

    if (!hasQuery) {
        float emptyH = 92.0f;
        drawElevatedCard(x, y, w, emptyH, 12.0f, p.surface, p.border, 1.0f);
        drawText(MyString("Synthesis"), x + 16.0f, y + 14.0f, 13, p.text, false, true);
        MyString stLbl = app.isGeminiEnabled() ? MyString("Gemini Ready") : MyString("Offline C++");
        drawPill(stLbl, x + 92.0f, y + 11.0f, 22.0f, p.surfaceAlt, p.border,
                 app.isGeminiEnabled() ? p.green : p.amber, 10, 9.0f, true,
                 app.isGeminiEnabled() ? p.green : p.amber);
        drawText(MyString("Enter a query above or click any Starter Query chip below to synthesize Summary, Decisions, and Tone Cues."),
                 x + 16.0f, y + 48.0f, 12, p.muted);
        listenBtnRect = ClickRect();
        stopVoiceBtnRect = ClickRect();
        inspectGraphBtnRect = ClickRect();
        outNextY = y + emptyH + 12.0f;
        return;
    }

    // Parse lines of app.getSummaryText() into color-coded sections (Summary:, Decisions:, Tone Cues:)
    struct SynLine { MyString label; MyString body; sf::Color col; };
    DynamicArray<SynLine> lines(6);
    MyString raw = app.getSummaryText();
    int start = 0;
    while (start <= raw.length()) {
        int nl = raw.findFrom("\n", start);
        MyString seg = (nl >= 0) ? raw.substr(start, nl - start) : raw.substr(start, raw.length() - start);
        seg = seg.trim();
        if (!seg.isEmpty()) {
            SynLine sl;
            sl.col = p.blue;
            if (seg.startsWith("Summary:")) {
                sl.label = MyString("Summary:");
                sl.body = seg.substr(8, seg.length() - 8).trim();
                sl.col = p.blue;
            } else if (seg.startsWith("Decisions:")) {
                sl.label = MyString("Decisions:");
                sl.body = seg.substr(10, seg.length() - 10).trim();
                sl.col = p.green;
            } else if (seg.startsWith("Tone Cues:")) {
                sl.label = MyString("Tone Cues:");
                sl.body = seg.substr(10, seg.length() - 10).trim();
                sl.col = p.amber;
            } else {
                sl.body = seg;
                sl.col = p.text;
            }
            lines.pushBack(sl);
        }
        if (nl < 0) break;
        start = nl + 1;
    }

    float labelColW = 86.0f;
    float bodyMaxW = maxF(180.0f, w - 36.0f - labelColW);
    DynamicArray<MyString> wrappedBodies(6);
    float bodyTotalH = 0.0f;
    const float bodyLH = 17.5f;
    for (int i = 0; i < lines.size(); ++i) {
        MyString wb = wrapTextManual(lines[i].body, uiFont, 12, bodyMaxW, false);
        wrappedBodies.pushBack(wb);
        bodyTotalH += static_cast<float>(countLines(wb)) * bodyLH + 6.0f;
    }
    if (lines.isEmpty()) bodyTotalH = 22.0f;

    float cardH = 48.0f + bodyTotalH + 10.0f;
    drawElevatedCard(x, y, w, cardH, 12.0f, p.surface, p.border, 1.0f);

    // Header row
    drawText(MyString("Synthesis"), x + 16.0f, y + 13.0f, 13, p.text, false, true);

    MyString statusLbl = app.isSummaryPending()
        ? MyString("Syncing...")
        : (app.didSummaryUseGemini()
            ? (MyString("Gemini Live  |  ") + fmtDouble(totalMs, 1) + MyString(" ms"))
            : (MyString("Offline C++  |  ") + fmtDouble(totalMs, 1) + MyString(" ms")));
    sf::Color stCol = app.didSummaryUseGemini() ? p.green : p.amber;
    sf::Color stBg  = app.didSummaryUseGemini() ? p.greenBg : p.amberBg;
    float stX = x + 92.0f;
    drawPill(statusLbl, stX, y + 10.0f, 24.0f, stBg, p.border, stCol, 10, 9.0f, true, stCol);

    if (winW >= 1140) {
        MyString scopeInfo = (diag.usedTeamPartition ? (MyString("TeamHash[") + app.getEffectiveTeamFilter() + MyString("]")) : MyString("Global"))
            + MyString("  |  ") + (diag.usedSubstringFallback ? MyString("SUBSTR") : (diag.usedOrFallback ? MyString("OR") : MyString("AND")));
        float stW = measureTextWidth(statusLbl, 10) + 30.0f;
        drawText(scopeInfo, stX + stW + 10.0f, y + 15.0f, 10, p.muted, true);
    }

    // Top-right action buttons: Listen | Stop | Inspect in Graph ->
    float rx = x + w - 14.0f;
    float actH = 24.0f;
    float actY = y + 10.0f;

    MyString gLbl("Inspect in Graph ->");
    float gW = measureTextWidth(gLbl, 11) + 20.0f;
    rx -= gW;
    inspectGraphBtnRect = ClickRect(rx, actY, gW, actH);
    drawPill(gLbl, rx, actY, actH,
             inspectGraphBtnRect.contains(mx, my) ? p.coralBg : p.surfaceAlt,
             inspectGraphBtnRect.contains(mx, my) ? p.coral : p.border, p.coral, 11, 10.0f);

    rx -= 6.0f;
    MyString stopLbl("Stop");
    float stopW = measureTextWidth(stopLbl, 11) + 18.0f;
    rx -= stopW;
    stopVoiceBtnRect = ClickRect(rx, actY, stopW, actH);
    drawPill(stopLbl, rx, actY, actH, p.surfaceAlt, p.border,
             app.isSpeaking() ? p.red : p.muted, 11, 9.0f);

    rx -= 6.0f;
    MyString lisLbl = app.isSpeaking() ? MyString("Speaking...") : MyString("Listen");
    float lisW = measureTextWidth(lisLbl, 11) + 18.0f;
    rx -= lisW;
    listenBtnRect = ClickRect(rx, actY, lisW, actH);
    drawPill(lisLbl, rx, actY, actH,
             listenBtnRect.contains(mx, my) ? p.blueBg : p.surfaceAlt,
             listenBtnRect.contains(mx, my) ? p.blue : p.border, p.blue, 11, 9.0f);

    // Body sections
    float cy = y + 44.0f;
    for (int i = 0; i < lines.size(); ++i) {
        if (!lines[i].label.isEmpty()) {
            drawText(lines[i].label, x + 16.0f, cy, 11, lines[i].col, false, true);
            drawText(wrappedBodies[i], x + 16.0f + labelColW, cy, 12, p.text);
        } else {
            drawText(wrappedBodies[i], x + 16.0f, cy, 12, p.text);
        }
        cy += static_cast<float>(countLines(wrappedBodies[i])) * bodyLH + 6.0f;
    }

    outNextY = y + cardH + 12.0f;
}

void GUIManager::drawSearchTab(const ThemePalette& p, float mx, float my) {
    presetChipRects.clear();
    hitCardRects.clear();

    const float padX = 20.0f;
    const float w = static_cast<float>(winW) - padX * 2.0f;
    float y = 68.0f;

    // 1. Search & Control Strip (Team Dropdown + Input + Clear + Search + < Back)
    MyString backLbl = MyString("< Back (") + fmtInt(app.getHistoryCount()) + MyString(")");
    float backW = measureTextWidth(backLbl, 11, false, true) + 22.0f;
    float barW = w - backW - 10.0f;
    float barH = 44.0f;

    backBtnRect = ClickRect(padX + barW + 10.0f, y, backW, barH);
    bool canBack = app.getHistoryCount() > 0;
    bool backHov = canBack && backBtnRect.contains(mx, my);
    drawElevatedCard(backBtnRect.x, backBtnRect.y, backBtnRect.w, backBtnRect.h, 22.0f,
                     backHov ? p.coralBg : p.surface,
                     backHov ? p.coral : p.border, 1.0f);
    drawText(backLbl, backBtnRect.x + 11.0f, backBtnRect.y + 14.0f, 11,
             canBack ? (backHov ? p.coral : p.text) : p.muted, false, true);

    drawElevatedCard(padX, y, barW, barH, 22.0f, p.surface,
                     searchFocused ? p.coral : p.borderStrong, searchFocused ? 1.5f : 1.0f);

    MyString teamLbl = selectedTeamMode.equals("AUTO")
        ? MyString("AUTO v")
        : (selectedTeamMode.equals("ALL") ? MyString("ALL v") : (selectedTeamMode + MyString(" v")));
    float tdW = maxF(86.0f, measureTextWidth(teamLbl, 11, false, true) + 22.0f);
    teamDropRect = ClickRect(padX + 6.0f, y + 6.0f, tdW, barH - 12.0f);
    drawRoundedRect(teamDropRect.x, teamDropRect.y, teamDropRect.w, teamDropRect.h, 16.0f,
                    teamMenuOpen ? p.blueBg : p.surfaceAlt,
                    teamMenuOpen ? p.blue : p.border, 1.0f);
    drawText(teamLbl, teamDropRect.x + 11.0f, teamDropRect.y + 8.0f, 11,
             teamMenuOpen ? p.blue : p.text, false, true);

    float btnD = barH - 12.0f;
    searchBtnRect = ClickRect(padX + barW - btnD - 6.0f, y + 6.0f, btnD, btnD);
    sf::CircleShape sendCirc(btnD * 0.5f);
    sendCirc.setFillColor(searchBtnRect.contains(mx, my) ? sf::Color(198, 62, 36) : p.coral);
    sendCirc.setPosition({searchBtnRect.x, searchBtnRect.y});
    window.draw(sendCirc);
    float goW = measureTextWidth(MyString(">"), 13, true, true);
    drawText(MyString(">"), searchBtnRect.x + (btnD - goW) * 0.5f, searchBtnRect.y + 6.0f, 13, sf::Color::White, true, true);

    float inX = teamDropRect.x + teamDropRect.w + 10.0f;
    float inRight = searchBtnRect.x - 8.0f;
    if (!inputBuffer.isEmpty()) {
        float cSz = 22.0f;
        clearBtnRect = ClickRect(searchBtnRect.x - cSz - 8.0f, y + (barH - cSz) * 0.5f, cSz, cSz);
        bool cHov = clearBtnRect.contains(mx, my);
        drawRoundedRect(clearBtnRect.x, clearBtnRect.y, cSz, cSz, 11.0f, p.surfaceAlt,
                        cHov ? p.coral : p.border, 1.0f);
        drawText(MyString("x"), clearBtnRect.x + 7.0f, clearBtnRect.y + 3.0f, 11,
                 cHov ? p.coral : p.muted, true, true);
        inRight = clearBtnRect.x - 8.0f;
    } else {
        clearBtnRect = ClickRect();
    }
    float inW = maxF(60.0f, inRight - inX);
    inputRect = ClickRect(inX, y + 4.0f, inW, barH - 8.0f);

    bool caretOn = (static_cast<int>(caretTimer * 2.0f) % 2 == 0);
    if (inputBuffer.isEmpty()) {
        if (searchFocused && caretOn) {
            sf::RectangleShape caret({2.0f, 16.0f});
            caret.setPosition({inX + 2.0f, y + 14.0f});
            caret.setFillColor(p.coral);
            window.draw(caret);
        }
        drawText(MyString("Search AMI meetings... (Enter to search, Tab for Trie autocomplete)"),
                 inX + 8.0f, y + 14.0f, 12, p.muted);
    } else {
        MyString vis = inputBuffer;
        while (vis.length() > 4 && measureTextWidth(vis, 12) > inW - 10.0f) {
            vis = vis.substr(1, vis.length() - 1);
        }
        drawText(vis, inX + 2.0f, y + 14.0f, 12, p.text);
        if (searchFocused && caretOn) {
            float cx = inX + 2.0f + measureTextWidth(vis, 12) + 2.0f;
            sf::RectangleShape caret({2.0f, 16.0f});
            caret.setPosition({cx, y + 14.0f});
            caret.setFillColor(p.coral);
            window.draw(caret);
        }
    }
    y += barH + 10.0f;

    // 2. Multi-Row Wrapped Starter Query Chips (all 8 presets from test_queries.txt)
    const DynamicArray<PresetQuery>& presets = app.getPresets();
    if (!presets.isEmpty()) {
        drawText(MyString("STARTER QUERIES:"), padX, y + 5.0f, 10, p.muted, false, true);
        float px = padX + 108.0f;
        float rowH = 24.0f;
        for (int i = 0; i < presets.size(); ++i) {
            MyString lbl = presets[i].label;
            float cw = measureTextWidth(lbl, 11) + 18.0f;
            if (px + cw > padX + w && px > padX + 108.0f) {
                px = padX;
                y += rowH + 6.0f;
            }
            ClickRect cr(px, y, cw, rowH);
            presetChipRects.pushBack(cr);
            bool activePreset = app.getCurrentQuery().equals(presets[i].query);
            bool hov = cr.contains(mx, my);
            drawPill(lbl, cr.x, cr.y, cr.h,
                     activePreset ? p.coralBg : (hov ? p.surfaceAlt : p.surface),
                     activePreset ? p.coral : (hov ? p.blue : p.border),
                     activePreset ? p.coral : (hov ? p.text : p.muted),
                     11, 9.0f);
            px += cw + 8.0f;
        }
        y += rowH + 12.0f;
    }

    // 3. Synthesis Card
    float splitY = y;
    drawSynthesisCard(p, padX, y, w, mx, my, splitY);

    // 4. Split Results (~58%) and [t-1, t, t+1] Context Window (~40%)
    const float gap = 16.0f;
    float leftW = snapPx(w * 0.58f);
    float rightX = padX + leftW + gap;
    float rightW = w - leftW - gap;
    float panelH = maxF(180.0f, static_cast<float>(winH) - splitY - 14.0f);

    hitsSplitX = rightX - gap * 0.5f;

    // Left Panel: Top-10 BM25 Hits
    drawElevatedCard(padX, splitY, leftW, panelH, 12.0f, p.surface, p.border, 1.0f);
    const DynamicArray<SearchResult>& results = app.getResults();
    bool hasQuery = !app.getCurrentQuery().isEmpty();

    MyString hitsHdr = hasQuery
        ? (MyString("TOP-10 BM25 HITS (") + fmtInt(results.size()) + MyString(")"))
        : MyString("TOP-10 BM25 HITS");
    drawText(hitsHdr, padX + 16.0f, splitY + 12.0f, 11, p.muted, false, true);

    if (hasQuery) {
        const SearchDiagnostics& diag = app.getDiagnostics();
        MyString diagStr = MyString("Scanned ") + fmtInt(diag.scannedCorpusTurns) + MyString(" turns | ")
            + fmtDouble(app.getLastSearchMs(), 2) + MyString(" ms");
        float dw = measureTextWidth(diagStr, 10, true);
        drawText(diagStr, padX + leftW - dw - 16.0f, splitY + 13.0f, 10, p.muted, true);
    }

    float listTop = splitY + 38.0f;
    float listH = maxF(60.0f, panelH - 46.0f);
    hitsViewTop = listTop;
    hitsViewBottom = listTop + listH;

    sf::View prevHitsView = pushClippedViewport(window, winW, winH, padX + 2.0f, listTop, leftW - 4.0f, listH);
    float hy = listTop + 4.0f - hitsScrollY;
    float hyStart = hy;

    if (!hasQuery) {
        drawText(MyString("No search executed yet. Click any Starter Query chip or type keywords like 'LCD screen', 'titanium', or 'favorite animal'."),
                 padX + 16.0f, hy + 12.0f, 12, p.muted);
        hy += 50.0f;
        listenBtnRect = ClickRect();
        stopVoiceBtnRect = ClickRect();
        inspectGraphBtnRect = ClickRect();
    } else if (results.isEmpty()) {
        drawText(MyString("No matching turns found. Try switching Team Scope to ALL or simplifying your query."),
                 padX + 16.0f, hy + 12.0f, 12, p.muted);
        hy += 44.0f;
    } else {
        const float bodyLH = 17.0f;
        for (int i = 0; i < results.size(); ++i) {
            const SearchResult& r = results[i];
            TurnNode* t = r.turn;
            if (!t) continue;
            bool isSel = (i == app.getSelectedResultIdx());

            MyString wBody = wrapTextManual(t->text, uiFont, 12, leftW - 52.0f, false);
            int bLines = countLines(wBody);
            float rh = 34.0f + static_cast<float>(bLines) * bodyLH + 10.0f;

            ClickRect rr(padX + 12.0f, hy, leftW - 24.0f, rh);
            hitCardRects.pushBack(clipClickRect(rr, listTop, listTop + listH));
            bool hov = rr.contains(mx, my) && my >= listTop && my <= listTop + listH;

            drawRoundedRect(rr.x, rr.y, rr.w, rr.h, 10.0f,
                            isSel ? p.coralBg : (hov ? p.surfaceAlt : p.bg),
                            isSel ? p.coral : (hov ? p.borderStrong : p.border),
                            isSel ? 1.5f : 1.0f);

            MyString rankTag = MyString("#") + fmtInt(i + 1) + MyString("  ")
                + t->meetingId + MyString(" | ") + t->timestamp + MyString(" | ")
                + t->speaker + MyString(" [") + t->speakerRole + MyString("]");
            drawText(rankTag, rr.x + 12.0f, rr.y + 8.0f, 11, isSel ? p.coral : p.blue, false, true);

            MyString matchKind = r.isSubstringHit ? MyString("SUBSTR") : (r.isAndMatch ? MyString("AND") : MyString("OR"));
            MyString scoreTag = matchKind + MyString("  ") + fmtDouble(r.finalScore, 2);
            float stw = measureTextWidth(scoreTag, 10, true);
            drawText(scoreTag, rr.x + rr.w - stw - 12.0f, rr.y + 9.0f, 10,
                     r.isAndMatch ? p.green : p.muted, true);

            drawText(wBody, rr.x + 12.0f, rr.y + 28.0f, 12, p.text);
            hy += rh + 8.0f;
        }
    }
    hitsContentH = (hy - hyStart) + 12.0f;
    window.setView(prevHitsView);

    // Right Panel: [t-1, t, t+1] Dialogue Context Window (DoublyLinkedList)
    drawElevatedCard(rightX, splitY, rightW, panelH, 12.0f, p.surface, p.border, 1.0f);
    drawText(MyString("CONTEXT WINDOW [t-1, t, t+1]"), rightX + 16.0f, splitY + 12.0f, 11, p.muted, false, true);

    if (hasQuery && !app.getContextWindow().isEmpty()) {
        float bx = rightX + rightW - 14.0f;
        MyString stLbl("Stop");
        float stW = measureTextWidth(stLbl, 10) + 16.0f;
        bx -= stW;
        stopContextBtnRect = ClickRect(bx, splitY + 8.0f, stW, 22.0f);
        drawPill(stLbl, bx, splitY + 8.0f, 22.0f, p.surfaceAlt, p.border,
                 app.isSpeaking() ? p.red : p.muted, 10, 8.0f);

        bx -= 6.0f;
        MyString spkLbl("Speak Context");
        float spkW = measureTextWidth(spkLbl, 10) + 18.0f;
        bx -= spkW;
        speakContextBtnRect = ClickRect(bx, splitY + 8.0f, spkW, 22.0f);
        drawPill(spkLbl, bx, splitY + 8.0f, 22.0f,
                 speakContextBtnRect.contains(mx, my) ? p.blueBg : p.surfaceAlt,
                 speakContextBtnRect.contains(mx, my) ? p.blue : p.border, p.blue, 10, 9.0f);
    } else {
        speakContextBtnRect = ClickRect();
        stopContextBtnRect = ClickRect();
    }

    sf::View prevCtxView = pushClippedViewport(window, winW, winH, rightX + 2.0f, listTop, rightW - 4.0f, listH);
    float cy = listTop + 4.0f - ctxScrollY;
    float cyStart = cy;

    if (!hasQuery) {
        MyString prompt = wrapTextManual(
            MyString("Select any search hit to inspect its [t-1, t, t+1] neighboring dialogue turns bridged via DoublyLinkedList."),
            uiFont, 12, rightW - 36.0f, false);
        drawText(prompt, rightX + 16.0f, cy + 12.0f, 12, p.muted);
        cy += 54.0f;
    } else {
        const DynamicArray<TurnNode*>& ctx = app.getContextWindow();
        TurnNode* sel = app.getSelectedTurn();
        if (ctx.isEmpty()) {
            drawText(MyString("No context turns available for this selection."),
                     rightX + 16.0f, cy + 12.0f, 12, p.muted);
            cy += 40.0f;
        } else {
            const float ctxLH = 17.0f;
            for (int i = 0; i < ctx.size(); ++i) {
                TurnNode* ct = ctx[i];
                if (!ct) continue;
                bool isMatch = (sel && ct->turnId == sel->turnId);
                MyString badgeLbl = isMatch ? MyString("t  MATCH")
                    : ((sel && ct->turnId < sel->turnId) ? MyString("t-1  PREV") : MyString("t+1  NEXT"));
                sf::Color accent = isMatch ? p.coral : p.blue;
                sf::Color cardBg = isMatch ? p.coralBg : p.blueBg;

                MyString wTxt = wrapTextManual(ct->text, uiFont, 12, rightW - 56.0f, false);
                float ch = 36.0f + static_cast<float>(countLines(wTxt)) * ctxLH + 12.0f;

                float cardX = rightX + 12.0f;
                float cardW = rightW - 24.0f;
                drawRoundedRect(cardX, cy, cardW, ch, 10.0f, cardBg, accent, isMatch ? 1.5f : 1.0f);

                sf::RectangleShape bar({3.5f, ch - 12.0f});
                bar.setPosition({cardX + 6.0f, cy + 6.0f});
                bar.setFillColor(accent);
                window.draw(bar);

                drawPill(badgeLbl, cardX + 16.0f, cy + 8.0f, 20.0f, p.surface, accent, accent, 9, 7.0f);
                float bw = measureTextWidth(badgeLbl, 9) + 14.0f;
                MyString meta = ct->timestamp + MyString(" | ") + ct->speaker + MyString(" [") + ct->speakerRole + MyString("]");
                float availMetaW = maxF(80.0f, cardW - 32.0f - bw);
                if (measureTextWidth(meta, 10, false, isMatch) > availMetaW) {
                    int cutLen = meta.length();
                    while (cutLen > 12 && measureTextWidth(truncateWithEllipsis(meta, cutLen), 10, false, isMatch) > availMetaW) {
                        cutLen -= 2;
                    }
                    meta = truncateWithEllipsis(meta, cutLen);
                }
                drawText(meta, cardX + 22.0f + bw, cy + 11.0f, 10, p.muted, false, isMatch);
                drawText(wTxt, cardX + 16.0f, cy + 32.0f, 12, p.text);
                cy += ch + 10.0f;
            }
        }
    }
    ctxContentH = (cy - cyStart) + 12.0f;
    window.setView(prevCtxView);
}

void GUIManager::drawGraphTab(const ThemePalette& p, float mx, float my) {
    graphNodeRects.clear();
    graphNodeIds.clear();
    graphRecRects.clear();
    graphRecIds.clear();
    graphTeamChipRects.clear();
    graphTeamChipIds.clear();
    hoveredGraphNodeIdx = -1;

    const float pad = 18.0f;
    const float topY = 56.0f + 14.0f;
    const float totalH = static_cast<float>(winH) - topY - 14.0f;
    float sideW = minF(340.0f, static_cast<float>(winW) * 0.30f);
    float canvasW = static_cast<float>(winW) - sideW - pad * 3.0f;
    float canvasX = pad;
    float sideX = canvasX + canvasW + pad;

    const WeightedGraph& graph = app.getGraph();
    const DynamicArray<GraphRec>& recs = app.getGraphRecommendations();
    const DynamicArray<int>& dTrail = app.getDijkstraTrail();

    TurnNode* sel = app.getSelectedTurn();
    int centerIdx = (sel && sel->meetingIdx >= 0 && sel->meetingIdx < graph.getNodeCount())
        ? sel->meetingIdx : 0;

    DynamicArray<int> ring1(8), ring2(12);
    auto isAdded = [&](int mIdx) -> bool {
        return mIdx == centerIdx || ring1.contains(mIdx) || ring2.contains(mIdx);
    };

    if (centerIdx >= 0 && centerIdx < graph.getNodeCount()) {
        const MeetingNode& cNode = graph.getNode(centerIdx);
        for (int i = 0; i < cNode.adj.size() && ring1.size() < 6; ++i) {
            int nb = cNode.adj[i].targetIdx;
            if (nb >= 0 && nb < graph.getNodeCount() && !isAdded(nb)) ring1.pushBack(nb);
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
        const MeetingNode& r1 = graph.getNode(u);
        for (int e = 0; e < r1.adj.size() && ring2.size() < 8; ++e) {
            int v = r1.adj[e].targetIdx;
            if (v >= 0 && v < graph.getNodeCount() && !isAdded(v)) ring2.pushBack(v);
        }
    }
    for (int i = 0; i < dTrail.size(); ++i) {
        int nb = dTrail[i];
        if (nb >= 0 && nb < graph.getNodeCount() && !isAdded(nb)) ring2.pushBack(nb);
    }

    // 1. Main Graph Canvas
    drawElevatedCard(canvasX, topY, canvasW, totalH, 14.0f, p.surface, p.border, 1.0f);

    float headerH = 56.0f;
    MyString startLabel = (centerIdx >= 0 && centerIdx < graph.getNodeCount())
        ? (graph.getNode(centerIdx).meetingId + MyString("  (Team ") + graph.getNode(centerIdx).teamId + MyString(")"))
        : MyString("Corpus Root");
    drawText(MyString("Semantic Graph Explorer  |  ") + startLabel, canvasX + 18.0f, topY + 12.0f, 13, p.text, false, true);
    drawText(fmtInt(graph.getNodeCount()) + MyString(" vertices  |  ") + fmtInt(graph.getEdgeCount())
             + MyString(" edges  |  Left-click: recenter, Right-click: Dijkstra target"),
             canvasX + 18.0f, topY + 34.0f, 10, p.muted);

    const char stChars[4] = { 'a', 'b', 'c', 'd' };
    sf::Color stCols[4] = { p.blue, p.coral, p.green, p.amber };
    float lx = canvasX + canvasW - 14.0f;
    for (int k = 3; k >= 0; --k) {
        MyString lbl = MyString("Stg ") + fmtChar(stChars[k]);
        float pw = measureTextWidth(lbl, 10) + 24.0f;
        lx -= pw;
        drawPill(lbl, lx, topY + 12.0f, 20.0f, p.surfaceAlt, p.border, stCols[k], 10, 8.0f, true, stCols[k]);
        lx -= 6.0f;
    }

    float plotY = topY + headerH;
    float plotH = totalH - headerH - 16.0f;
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

    DynamicArray<int> visNodes(20), visHop(20);
    DynamicArray<float> visX(20), visY(20);
    const double PI = 3.14159265358979323846;

    visNodes.pushBack(centerIdx); visX.pushBack(cx); visY.pushBack(cy); visHop.pushBack(0);
    for (int i = 0; i < ring1.size(); ++i) {
        double ang = -PI / 2.0 + (2.0 * PI * static_cast<double>(i)) / static_cast<double>(ring1.size());
        visNodes.pushBack(ring1[i]);
        visX.pushBack(clampF(cx + r1 * static_cast<float>(std::cos(ang)), canvasX + 46.0f, canvasX + canvasW - 46.0f));
        visY.pushBack(clampF(cy + r1 * static_cast<float>(std::sin(ang)), plotY + 36.0f, plotY + plotH - 36.0f));
        visHop.pushBack(1);
    }
    for (int i = 0; i < ring2.size(); ++i) {
        double ang = -PI / 2.0 + (PI / maxF(1.0f, static_cast<float>(ring2.size())))
                     + (2.0 * PI * static_cast<double>(i)) / static_cast<double>(ring2.size());
        visNodes.pushBack(ring2[i]);
        visX.pushBack(clampF(cx + r2 * static_cast<float>(std::cos(ang)), canvasX + 42.0f, canvasX + canvasW - 42.0f));
        visY.pushBack(clampF(cy + r2 * static_cast<float>(std::sin(ang)), plotY + 32.0f, plotY + plotH - 32.0f));
        visHop.pushBack(2);
    }

    auto findVisSlot = [&](int mIdx) -> int {
        for (int i = 0; i < visNodes.size(); ++i) if (visNodes[i] == mIdx) return i;
        return -1;
    };
    auto isDijkstraEdge = [&](int u, int v) -> bool {
        for (int i = 0; i + 1 < dTrail.size(); ++i) {
            if ((dTrail[i] == u && dTrail[i + 1] == v) || (dTrail[i] == v && dTrail[i + 1] == u)) return true;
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

            float x1 = visX[i], y1 = visY[i], x2 = visX[j], y2 = visY[j];
            float dx = x2 - x1, dy = y2 - y1;
            float len = std::sqrt(dx * dx + dy * dy);
            if (len < 1.0f) continue;

            float thick = isPath ? 3.0f : (touchesCenter ? 1.6f : 1.0f);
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
                float ew = measureTextWidth(eLbl, 9) + 10.0f;
                float eh = 17.0f;
                drawRoundedRect(lxMid - ew * 0.5f, lyMid - eh * 0.5f, ew, eh, 6.0f,
                                p.surface, isPath ? p.amber : p.borderStrong, 1.0f);
                drawText(eLbl, lxMid - ew * 0.5f + 5.0f, lyMid - eh * 0.5f + 2.0f, 9,
                         isPath ? p.amber : p.muted);
            }
        }
    }

    for (int i = 0; i < visNodes.size(); ++i) {
        int mIdx = visNodes[i];
        if (mIdx < 0 || mIdx >= graph.getNodeCount()) continue;
        const MeetingNode& mn = graph.getNode(mIdx);

        float nr = (visHop[i] == 0) ? 35.0f : ((visHop[i] == 1) ? 29.0f : 25.0f);
        float nx = visX[i], ny = visY[i];
        bool inPath = dTrail.contains(mIdx);
        bool isTarget = (dTrail.size() > 1 && dTrail[dTrail.size() - 1] == mIdx);

        sf::Color nodeCol = p.blue;
        if (mn.stage == 'b') nodeCol = p.coral;
        else if (mn.stage == 'c') nodeCol = p.green;
        else if (mn.stage == 'd') nodeCol = p.amber;

        ClickRect nBox(nx - nr, ny - nr, nr * 2.0f, nr * 2.0f);
        graphNodeRects.pushBack(nBox);
        graphNodeIds.pushBack(mIdx);
        bool hov = nBox.contains(mx, my);
        if (hov) hoveredGraphNodeIdx = mIdx;

        if (visHop[i] == 0 || isTarget || hov) {
            float haloR = nr + 5.0f;
            sf::CircleShape halo(haloR);
            halo.setFillColor(sf::Color::Transparent);
            halo.setOutlineColor(isTarget ? p.amber : (hov ? p.blue : p.coral));
            halo.setOutlineThickness(1.8f);
            halo.setPosition({nx - haloR, ny - haloR});
            window.draw(halo);
        }

        sf::CircleShape nodeShadow(nr);
        nodeShadow.setFillColor(sf::Color(24, 27, 34, 22));
        nodeShadow.setPosition({nx - nr, ny - nr + 2.5f});
        window.draw(nodeShadow);

        sf::CircleShape circ(nr);
        circ.setFillColor(p.surface);
        circ.setOutlineColor(inPath ? p.amber : nodeCol);
        circ.setOutlineThickness(visHop[i] == 0 ? 2.8f : 2.1f);
        circ.setPosition({nx - nr, ny - nr});
        window.draw(circ);

        unsigned int idSz = (visHop[i] == 0) ? 11u : ((visHop[i] == 1) ? 10u : 9u);
        float tw = measureTextWidth(mn.meetingId, idSz, true, true);
        drawText(mn.meetingId, nx - tw * 0.5f, ny - static_cast<float>(idSz) * 0.65f, idSz, p.text, true, true);

        if (visHop[i] == 0) {
            float cw = measureTextWidth(MyString("CENTER"), 8, false, true);
            drawText(MyString("CENTER"), nx - cw * 0.5f, ny + 7.0f, 8, p.coral, false, true);
        } else {
            MyString hopLbl = (visHop[i] == 1 ? MyString("1-hop") : MyString("2-hop"))
                + (isTarget ? MyString(" [TGT]") : MyString(""));
            float hw2 = measureTextWidth(hopLbl, 9);
            drawText(hopLbl, nx - hw2 * 0.5f, ny + nr + (isTarget ? 7.0f : 4.0f), 9,
                     isTarget ? p.amber : p.muted);
        }
    }

    if (hoveredGraphNodeIdx >= 0 && hoveredGraphNodeIdx < graph.getNodeCount()) {
        const MeetingNode& hn = graph.getNode(hoveredGraphNodeIdx);
        float tipW = minF(340.0f, canvasW - 24.0f);
        float tipH = 76.0f;
        float tipX = canvasX + 14.0f;
        float tipY = topY + totalH - tipH - 14.0f;
        drawElevatedCard(tipX, tipY, tipW, tipH, 10.0f, p.surface, p.borderStrong, 1.1f);
        drawText(hn.meetingId + MyString(" | Team ") + hn.teamId + MyString(" | ")
                 + fmtInt(hn.turnCount) + MyString(" turns"),
                 tipX + 12.0f, tipY + 8.0f, 11, p.coral, false, true);
        MyString edgesInfo("Links: ");
        for (int e = 0; e < minF(3, hn.adj.size()); ++e) {
            if (e > 0) edgesInfo.append(" | ");
            edgesInfo.append(graph.getNode(hn.adj[e].targetIdx).meetingId);
            edgesInfo.append("(");
            edgesInfo.append(fmtDouble(hn.adj[e].weight, 1));
            edgesInfo.append(")");
        }
        drawText(edgesInfo, tipX + 12.0f, tipY + 28.0f, 10, p.text);
        drawText(MyString("Left-click: recenter   |   Right-click: Dijkstra target"),
                 tipX + 12.0f, tipY + 48.0f, 9, p.muted);
    }

    // 2. Right Inspector Sidebar
    drawElevatedCard(sideX, topY, sideW, totalH, 14.0f, p.surface, p.border, 1.0f);
    float sy = topY + 16.0f;

    drawText(MyString("DIJKSTRA SHORTEST PATH (MINHEAP)"), sideX + 14.0f, sy, 10, p.amber, false, true);
    sy += 18.0f;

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
    MyString wdPath = wrapTextManual(dPathStr, monoFont, 11, sideW - 36.0f, false);
    float dpH = 18.0f + static_cast<float>(countLines(wdPath)) * 15.4f;
    drawRoundedRect(sideX + 12.0f, sy, sideW - 24.0f, dpH, 8.0f, p.amberBg, p.border, 1.0f);
    drawText(wdPath, sideX + 20.0f, sy + 8.0f, 11, p.amber, true);
    sy += dpH + 14.0f;

    if (centerIdx >= 0 && centerIdx < graph.getNodeCount()) {
        const MyString& cTeam = graph.getNode(centerIdx).teamId;
        drawText(MyString("TEAM SESSIONS (") + cTeam + MyString(")"), sideX + 14.0f, sy, 10, p.muted, false, true);
        sy += 18.0f;
        float cxp = sideX + 12.0f;
        for (int k = 0; k < graph.getNodeCount(); ++k) {
            if (!graph.getNode(k).teamId.equals(cTeam)) continue;
            MyString ml = graph.getNode(k).meetingId;
            float mw = measureTextWidth(ml, 10, true) + 14.0f;
            if (cxp + mw > sideX + sideW - 12.0f) break;
            ClickRect mr(cxp, sy, mw, 22.0f);
            graphTeamChipRects.pushBack(mr);
            graphTeamChipIds.pushBack(k);
            bool active = (k == centerIdx);
            drawPill(ml, mr.x, mr.y, mr.h,
                     active ? p.coralBg : p.surfaceAlt,
                     active ? p.coral : p.border,
                     active ? p.coral : p.text, 10, 7.0f);
            cxp += mw + 5.0f;
        }
        sy += 34.0f;
    }

    drawText(MyString("1-HOP / 2-HOP BFS RECOMMENDATIONS (QUEUE)"), sideX + 14.0f, sy, 10, p.blue, false, true);
    sy += 18.0f;

    for (int i = 0; i < recs.size(); ++i) {
        if (sy + 52.0f > topY + totalH - 10.0f) break;
        const GraphRec& gr = recs[i];
        ClickRect rr(sideX + 12.0f, sy, sideW - 24.0f, 46.0f);
        graphRecRects.pushBack(rr);
        graphRecIds.pushBack(gr.meetingIdx);
        bool hov = rr.contains(mx, my);

        drawRoundedRect(rr.x, rr.y, rr.w, rr.h, 8.0f,
                        hov ? p.surfaceAlt : p.bg,
                        hov ? p.coral : p.border, 1.0f);
        MyString rTitle = MyString("#") + fmtInt(i + 1) + MyString(" ") + gr.meetingId
            + MyString("  (") + fmtInt(gr.hops) + MyString("-hop  w=") + fmtDouble(gr.score, 1) + MyString(")");
        drawText(rTitle, rr.x + 10.0f, rr.y + 6.0f, 11, hov ? p.coral : p.text, false, true);
        drawText(truncateWithEllipsis(gr.viaTopics, 38), rr.x + 10.0f, rr.y + 25.0f, 10, p.muted);
        sy += 52.0f;
    }
}

void GUIManager::drawPopovers(const ThemePalette& p, float mx, float my) {
    teamOptionRects.clear();
    suggestionRects.clear();
    if (activeView != 0) return;

    if (teamMenuOpen) {
        int cols = 3;
        int rows = (teamOptions.size() + cols - 1) / cols;
        float btnW = 92.0f, btnH = 26.0f, gap = 6.0f;
        float popW = static_cast<float>(cols) * btnW + static_cast<float>(cols - 1) * gap + 24.0f;
        float popH = 34.0f + static_cast<float>(rows) * (btnH + gap) + 6.0f;
        float popX = clampF(teamDropRect.x, 16.0f, static_cast<float>(winW) - popW - 16.0f);
        float popY = teamDropRect.y + teamDropRect.h + 8.0f;

        drawElevatedCard(popX, popY, popW, popH, 12.0f, p.surface, p.borderStrong, 1.2f);
        drawText(MyString("TEAM SCOPE (O(1) HASH TABLE):"), popX + 12.0f, popY + 8.0f, 10, p.blue, false, true);

        for (int i = 0; i < teamOptions.size(); ++i) {
            int col = i % cols, row = i / cols;
            float bx = popX + 12.0f + static_cast<float>(col) * (btnW + gap);
            float by = popY + 28.0f + static_cast<float>(row) * (btnH + gap);
            ClickRect r(bx, by, btnW, btnH);
            teamOptionRects.pushBack(r);
            bool act = teamOptions[i].equals(selectedTeamMode);
            bool hov = r.contains(mx, my);
            drawRoundedRect(bx, by, btnW, btnH, 7.0f,
                            act ? p.coralBg : (hov ? p.surface : p.bg),
                            act ? p.coral : p.border, act ? 1.2f : 1.0f);
            drawText(teamOptions[i], bx + 10.0f, by + 5.0f, 10, act ? p.coral : p.text, true, act);
        }
    }

    if (searchFocused && !suggestions.isEmpty() && !teamMenuOpen) {
        float itemH = 26.0f;
        float popH = 26.0f + static_cast<float>(suggestions.size()) * itemH + 6.0f;
        float popW = minF(300.0f, inputRect.w);
        float popX = inputRect.x;
        float popY = inputRect.y + inputRect.h + 8.0f;

        drawElevatedCard(popX, popY, popW, popH, 10.0f, p.surface, p.borderStrong, 1.2f);
        drawText(MyString("TRIE [Tab]: ") + autocompleteToken, popX + 12.0f, popY + 6.0f, 10, p.muted, false, true);

        for (int i = 0; i < suggestions.size(); ++i) {
            ClickRect sr(popX + 6.0f, popY + 24.0f + static_cast<float>(i) * itemH, popW - 12.0f, itemH - 2.0f);
            suggestionRects.pushBack(sr);
            bool active = (i == hoveredSuggestion || sr.contains(mx, my));
            if (active) drawRoundedRect(sr.x, sr.y, sr.w, sr.h, 6.0f, p.blueBg, p.blue, 1.0f);
            drawText(suggestions[i], sr.x + 10.0f, sr.y + 4.0f, 11, active ? p.blue : p.text, true, active);
        }
    }
}

void GUIManager::renderFrame() {
    if (dotGridBuiltW != winW || dotGridBuiltH != winH) rebuildDotGrid();

    ThemePalette p = getPalette();
    window.clear(p.bg);
    if (dotGridVerts.getVertexCount() > 0) window.draw(dotGridVerts);

    sf::Vector2f mpos = window.mapPixelToCoords(sf::Mouse::getPosition(window));
    float mx = mpos.x, my = mpos.y;

    drawTopNavBar(p, mx, my);
    if (activeView == 0) drawSearchTab(p, mx, my);
    else drawGraphTab(p, mx, my);
    drawPopovers(p, mx, my);

    if (toastTimer > 0.0f && !toastMessage.isEmpty()) {
        float tw = measureTextWidth(toastMessage, 11) + 26.0f;
        float tx = (static_cast<float>(winW) - tw) * 0.5f;
        drawElevatedCard(tx, 64.0f, tw, 26.0f, 13.0f, p.surface, p.coral, 1.2f);
        drawText(toastMessage, tx + 13.0f, 69.0f, 11, p.text, false, true);
    }

    window.display();
}

void GUIManager::handleMouseClick(float mx, float my, bool isRightClick) {
    if (activeView == 0 && teamMenuOpen) {
        for (int i = 0; i < teamOptionRects.size(); ++i) {
            if (teamOptionRects[i].contains(mx, my)) {
                selectedTeamMode = teamOptions[i];
                teamMenuOpen = false;
                if (!app.getCurrentQuery().isEmpty()) {
                    app.setTeamFilter(selectedTeamMode, true);
                }
                return;
            }
        }
        if (!teamDropRect.contains(mx, my)) teamMenuOpen = false;
    }

    if (activeView == 0 && !suggestionRects.isEmpty()) {
        for (int i = 0; i < suggestionRects.size(); ++i) {
            if (suggestionRects[i].contains(mx, my)) {
                applySuggestion(i);
                return;
            }
        }
    }

    if (logoRect.contains(mx, my)) { activeView = 0; return; }
    for (int i = 0; i < 2; ++i) {
        if (tabRects[i].contains(mx, my)) {
            activeView = i;
            teamMenuOpen = false;
            return;
        }
    }
    if (geminiSwitchRect.contains(mx, my)) {
        app.setGeminiEnabled(!app.isGeminiEnabled(), true);
        return;
    }

    if (activeView == 0) {
        if (teamDropRect.contains(mx, my)) { teamMenuOpen = !teamMenuOpen; return; }
        if (searchBtnRect.contains(mx, my)) { triggerSearch(inputBuffer, selectedTeamMode, true); return; }
        if (backBtnRect.contains(mx, my)) {
            if (app.goBack(true)) {
                inputBuffer = app.getCurrentQuery();
                selectedTeamMode = app.getActiveTeamFilter();
                hitsScrollY = 0.0f;
                ctxScrollY = 0.0f;
            }
            return;
        }
        if (!inputBuffer.isEmpty() && clearBtnRect.contains(mx, my)) {
            inputBuffer.clear();
            suggestions.clear();
            hoveredSuggestion = -1;
            searchFocused = true;
            caretTimer = 0.0f;
            return;
        }
        if (inputRect.contains(mx, my)) {
            searchFocused = true;
            caretTimer = 0.0f;
            window.requestFocus();
            return;
        }

        const DynamicArray<PresetQuery>& presets = app.getPresets();
        for (int i = 0; i < presetChipRects.size() && i < presets.size(); ++i) {
            if (presetChipRects[i].contains(mx, my)) {
                triggerSearch(presets[i].query, presets[i].teamFilter, true);
                return;
            }
        }

        if (listenBtnRect.contains(mx, my)) { app.speakText(app.getSummaryText()); return; }
        if (stopVoiceBtnRect.contains(mx, my) || stopContextBtnRect.contains(mx, my)) { app.stopSpeaking(); return; }
        if (inspectGraphBtnRect.contains(mx, my)) { activeView = 1; return; }
        if (speakContextBtnRect.contains(mx, my)) { app.speakSelectedContext(); return; }

        for (int i = 0; i < hitCardRects.size(); ++i) {
            if (hitCardRects[i].contains(mx, my)) {
                app.selectResult(i);
                ctxScrollY = 0.0f;
                return;
            }
        }
    } else {
        for (int i = 0; i < graphNodeRects.size(); ++i) {
            if (graphNodeRects[i].contains(mx, my)) {
                int mIdx = graphNodeIds[i];
                if (isRightClick) app.setCustomGraphTarget(mIdx);
                else app.jumpToMeeting(mIdx);
                return;
            }
        }
        for (int i = 0; i < graphRecRects.size(); ++i) {
            if (graphRecRects[i].contains(mx, my)) {
                int mIdx = graphRecIds[i];
                if (isRightClick) app.setCustomGraphTarget(mIdx);
                else app.jumpToMeeting(mIdx);
                return;
            }
        }
        for (int i = 0; i < graphTeamChipRects.size(); ++i) {
            if (graphTeamChipRects[i].contains(mx, my)) {
                app.jumpToMeeting(graphTeamChipIds[i]);
                return;
            }
        }
    }
}

void GUIManager::handleMouseScroll(float mx, float my, float delta) {
    if (activeView != 0) return;
    if (my < hitsViewTop || my > hitsViewBottom) return;
    float step = -delta * 36.0f;
    float viewH = maxF(60.0f, hitsViewBottom - hitsViewTop);
    if (mx < hitsSplitX) {
        hitsScrollY = clampF(hitsScrollY + step, 0.0f, maxF(0.0f, hitsContentH - viewH));
    } else {
        ctxScrollY = clampF(ctxScrollY + step, 0.0f, maxF(0.0f, ctxContentH - viewH));
    }
}

void GUIManager::handleEvents() {
    while (const auto event = window.pollEvent()) {
        if (event->is<sf::Event::Closed>()) {
            window.close();
            continue;
        }
        if (const auto* resEvt = event->getIf<sf::Event::Resized>()) {
            winW = (resEvt->size.x < 1024u) ? 1024u : resEvt->size.x;
            winH = (resEvt->size.y < 720u)  ? 720u  : resEvt->size.y;
            window.setView(sf::View(sf::FloatRect({0.0f, 0.0f}, {static_cast<float>(winW), static_cast<float>(winH)})));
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
            } else if (keyEvt->code == sf::Keyboard::Key::Enter) {
                if (hoveredSuggestion >= 0 && hoveredSuggestion < suggestions.size()) {
                    applySuggestion(hoveredSuggestion);
                } else {
                    triggerSearch(inputBuffer, selectedTeamMode, true);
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
                hoveredSuggestion = -1;
            } else if (keyEvt->code == sf::Keyboard::Key::F12) {
                MyString outPath = (activeView == 0) ? MyString("docs/gui_search.png") : MyString("docs/gui_graph.png");
                if (captureScreenshot(outPath)) {
                    toastMessage = MyString("Saved ") + outPath;
                    toastTimer = 2.5f;
                }
            }
            continue;
        }
        if (const auto* mouseEvt = event->getIf<sf::Event::MouseButtonPressed>()) {
            if (mouseEvt->button == sf::Mouse::Button::Left || mouseEvt->button == sf::Mouse::Button::Right) {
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

void GUIManager::setActiveTab(int tabIdx) {
    activeView = (tabIdx == 1) ? 1 : 0;
    teamMenuOpen = false;
    suggestions.clear();
    hitsScrollY = 0.0f;
    ctxScrollY = 0.0f;
    geminiAnim = app.isGeminiEnabled() ? 1.0f : 0.0f;
    if (!app.getCurrentQuery().isEmpty()) {
        inputBuffer = app.getCurrentQuery();
        selectedTeamMode = app.getActiveTeamFilter();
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
            toastTimer = maxF(0.0f, toastTimer - dt);
        }

        float targetGem = app.isGeminiEnabled() ? 1.0f : 0.0f;
        float diff = targetGem - geminiAnim;
        geminiAnim = (absF(diff) < 0.004f) ? targetGem : (geminiAnim + diff * minF(1.0f, dt * 14.0f));

        app.update();
        handleEvents();
        renderFrame();
    }
}
