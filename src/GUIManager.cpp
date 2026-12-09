#include "GUIManager.h"
#include "../modules/Heap.h"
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

MyString cleanTopicLabel(const MyString& raw) {
    MyString s = raw.trim();
    if (s.isEmpty()) return MyString("");

    int pos = s.find("same-team session", true);
    while (pos >= 0) {
        MyString left = s.substr(0, pos);
        MyString right = s.substr(pos + 17, s.length() - pos - 17);
        s = (left + MyString(" ") + right).trim();
        pos = s.find("same-team session", true);
    }

    pos = s.find("same-team:", true);
    while (pos >= 0) {
        MyString left = s.substr(0, pos);
        MyString right = s.substr(pos + 10, s.length() - pos - 10);
        s = (left + MyString(" ") + right).trim();
        pos = s.find("same-team:", true);
    }

    while (!s.isEmpty() && (s[0] == ',' || s[0] == ':' || myIsSpace(s[0]))) {
        s = s.substr(1, s.length() - 1);
    }
    return s.trim();
}

ClickRect clipClickRect(const ClickRect& r, float minY, float maxY) {
    float top = maxF(r.y, minY);
    float bot = minF(r.y + r.h, maxY);
    if (bot <= top) return ClickRect();
    return ClickRect(r.x, top, r.w, bot - top);
}

ClickRect clipClickRectBox(const ClickRect& r, float minX, float minY, float maxX, float maxY) {
    float left = maxF(r.x, minX);
    float right = minF(r.x + r.w, maxX);
    float top = maxF(r.y, minY);
    float bot = minF(r.y + r.h, maxY);
    if (right <= left || bot <= top) return ClickRect();
    return ClickRect(left, top, right - left, bot - top);
}

sf::View pushClippedViewport(sf::RenderWindow& win, unsigned int winW, unsigned int winH,
                             float x, float y, float w, float h) {
    sf::View prev = win.getView();
    if (w < 1.0f) w = 1.0f;
    if (h < 1.0f) h = 1.0f;
    sf::View v(sf::FloatRect({x, y}, {w, h}));
    v.setViewport(sf::FloatRect(
        {x / static_cast<float>(winW), y / static_cast<float>(winH)},
        {w / static_cast<float>(winW), h / static_cast<float>(winH)}
    ));
    win.setView(v);
    return prev;
}

struct DedupGraphEdge {
    int u;
    int v;
    double weight;
    MyString topics;

    DedupGraphEdge() : u(-1), v(-1), weight(0.0), topics("") {}
};

struct NeighborConn {
    int neighborIdx;
    double weight;
    MyString topics;

    NeighborConn() : neighborIdx(-1), weight(0.0), topics("") {}
    bool operator<(const NeighborConn& o) const {
        if (weight != o.weight) return weight < o.weight;
        return neighborIdx > o.neighborIdx;
    }
};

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
      inputBuffer(""),
      selectedTeamMode("AUTO"),
      searchFocused(true),
      teamMenuOpen(false),
      startersMenuOpen(false),
      suggestions(8),
      autocompleteToken(""),
      hoveredSuggestion(-1),
      conversationScrollY(0.0f),
      conversationContentH(0.0f),
      convViewTop(64.0f),
      convViewBottom(820.0f),
      scrollToLatestPending(false),
      toastMessage(""),
      toastTimer(0.0f),
      caretTimer(0.0f),
      dotGridVerts(sf::PrimitiveType::Points),
      dotGridBuiltW(0),
      dotGridBuiltH(0),
      presetChipRects(12),
      starterPopChipRects(12),
      teamOptionRects(16),
      teamOptions(16),
      suggestionRects(8),
      traceToggleRects(16),
      traceEvidenceRects(64),
      traceSpeakCtxRects(16),
      traceStopCtxRects(16),
      traceInspectGraphRects(16),
      answerListenRects(16),
      answerStopRects(16),
      answerInspectGraphRects(16),
      selectedGraphTeam("ALL"),
      minGraphWeight(0.0),
      graphZoom(1.0f),
      graphPanX(0.0f),
      graphPanY(0.0f),
      isPanningGraph(false),
      panDragged(false),
      panStartMouseX(0.0f),
      panStartMouseY(0.0f),
      panLastMouseX(0.0f),
      panLastMouseY(0.0f),
      pickDijkstraTargetMode(false),
      hoveredGraphNodeIdx(-1),
      graphSideScrollY(0.0f),
      graphSideContentH(0.0f),
      graphSideViewTop(0.0f),
      graphSideViewBottom(0.0f),
      graphSideX(0.0f),
      graphSideW(340.0f),
      graphFilterTeamRects(10),
      graphFilterTeamLabels(10),
      graphNodeRects(32),
      graphNodeIds(32),
      graphConnRects(32),
      graphConnIds(32),
      graphRecRects(16),
      graphRecIds(16),
      layoutNodeX(32),
      layoutNodeY(32),
      layoutTeamNames(8),
      layoutTeamCenterX(8),
      layoutTeamCenterY(8),
      graphLayoutBuilt(false) {
    graphWeightValues[0] = 0.0;
    graphWeightValues[1] = 15.0;
    graphWeightValues[2] = 25.0;
    graphWeightValues[3] = 35.0;
    populateTeamOptions();
}

void GUIManager::populateTeamOptions() {
    teamOptions.clear();
    teamOptions.pushBack(MyString("AUTO"));
    teamOptions.pushBack(MyString("ALL"));

    graphFilterTeamLabels.clear();
    graphFilterTeamLabels.pushBack(MyString("ALL"));

    const DynamicArray<MyString>& corpusTeams = app.getTeams();
    for (int i = 0; i < corpusTeams.size(); ++i) {
        if (!teamOptions.contains(corpusTeams[i])) {
            teamOptions.pushBack(corpusTeams[i]);
        }
        if (!graphFilterTeamLabels.contains(corpusTeams[i])) {
            graphFilterTeamLabels.pushBack(corpusTeams[i]);
        }
    }
}

void GUIManager::ensureGraphLayout() {
    const WeightedGraph& graph = app.getGraph();
    int n = graph.getNodeCount();
    if (graphLayoutBuilt && layoutNodeX.size() == n) return;

    layoutNodeX.clear();
    layoutNodeY.clear();
    layoutTeamNames.clear();
    layoutTeamCenterX.clear();
    layoutTeamCenterY.clear();

    if (n <= 0) {
        graphLayoutBuilt = true;
        return;
    }

    for (int i = 0; i < n; ++i) {
        const MyString& tid = graph.getNode(i).teamId;
        if (!layoutTeamNames.contains(tid)) {
            layoutTeamNames.pushBack(tid);
        }
    }

    // Sort team names alphabetically for deterministic placement
    for (int i = 0; i + 1 < layoutTeamNames.size(); ++i) {
        for (int j = i + 1; j < layoutTeamNames.size(); ++j) {
            if (layoutTeamNames[j] < layoutTeamNames[i]) {
                MyString tmp = layoutTeamNames[i];
                layoutTeamNames[i] = layoutTeamNames[j];
                layoutTeamNames[j] = tmp;
            }
        }
    }

    // 7-team staggered 2-row cluster layout (virtual space ~900x520 centered at 0,0)
    static const float kCluster7X[7] = { -330.0f, -110.0f, 110.0f, 330.0f, -220.0f, 0.0f, 220.0f };
    static const float kCluster7Y[7] = { -148.0f, -148.0f, -148.0f, -148.0f, 148.0f, 148.0f, 148.0f };
    const double PI = 3.14159265358979323846;

    int tCount = layoutTeamNames.size();
    for (int t = 0; t < tCount; ++t) {
        float cx = (t < 7) ? kCluster7X[t] : static_cast<float>((t - 3) * 200);
        float cy = (t < 7) ? kCluster7Y[t] : 0.0f;
        layoutTeamCenterX.pushBack(cx);
        layoutTeamCenterY.pushBack(cy);
    }

    for (int i = 0; i < n; ++i) {
        layoutNodeX.pushBack(0.0f);
        layoutNodeY.pushBack(0.0f);
    }

    for (int t = 0; t < tCount; ++t) {
        DynamicArray<int> members(6);
        for (int i = 0; i < n; ++i) {
            if (graph.getNode(i).teamId.equalsIgnoreCase(layoutTeamNames[t])) {
                members.pushBack(i);
            }
        }
        // Sort members by stage (a, b, c, d)
        for (int a = 0; a + 1 < members.size(); ++a) {
            for (int b = a + 1; b < members.size(); ++b) {
                if (graph.getNode(members[b]).stage < graph.getNode(members[a]).stage) {
                    int tmp = members[a];
                    members[a] = members[b];
                    members[b] = tmp;
                }
            }
        }

        float cx = layoutTeamCenterX[t];
        float cy = layoutTeamCenterY[t];
        int mCount = members.size();
        float clusterR = (mCount <= 1) ? 0.0f : ((mCount <= 3) ? 56.0f : 62.0f);
        double startAng = (mCount == 4) ? (-3.0 * PI / 4.0) : (-PI / 2.0);
        for (int k = 0; k < mCount; ++k) {
            double ang = startAng + (2.0 * PI * static_cast<double>(k)) / static_cast<double>(mCount > 0 ? mCount : 1);
            int nodeIdx = members[k];
            layoutNodeX[nodeIdx] = cx + clusterR * static_cast<float>(std::cos(ang));
            layoutNodeY[nodeIdx] = cy + clusterR * static_cast<float>(std::sin(ang));
        }
    }

    graphLayoutBuilt = true;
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
        "AI Search & Meeting Memory Engine — Pure C++ RAG",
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
    ensureGraphLayout();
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

void GUIManager::triggerSearch(const MyString& query, const MyString& teamMode) {
    MyString trimmed = query.trim();
    if (trimmed.isEmpty()) {
        toastMessage = "Type a query or click a starter query chip.";
        toastTimer = 2.0f;
        return;
    }
    selectedTeamMode = teamMode.isEmpty() ? MyString("AUTO") : teamMode;
    suggestions.clear();
    teamMenuOpen = false;
    startersMenuOpen = false;
    hoveredSuggestion = -1;
    activeView = 0;
    app.executeSearch(trimmed, selectedTeamMode, true, true);
    inputBuffer.clear();
    scrollToLatestPending = true;
}

void GUIManager::jumpToGraphForTurn(const ConversationTurn& turn) {
    int targetMeetingIdx = -1;
    if (turn.selectedHitIdx >= 0 && turn.selectedHitIdx < turn.hits.size() && turn.hits[turn.selectedHitIdx].turn) {
        targetMeetingIdx = turn.hits[turn.selectedHitIdx].turn->meetingIdx;
    } else if (!turn.answer.citations.isEmpty() && turn.answer.citations[0].turn) {
        targetMeetingIdx = turn.answer.citations[0].turn->meetingIdx;
    } else if (!turn.hits.isEmpty() && turn.hits[0].turn) {
        targetMeetingIdx = turn.hits[0].turn->meetingIdx;
    }

    if (targetMeetingIdx >= 0 && targetMeetingIdx < app.getGraph().getNodeCount()) {
        app.jumpToMeeting(targetMeetingIdx);
        const MyString& tid = app.getGraph().getNode(targetMeetingIdx).teamId;
        if (!selectedGraphTeam.equalsIgnoreCase("ALL") && !selectedGraphTeam.equalsIgnoreCase(tid)) {
            selectedGraphTeam = tid;
        }
    }
    teamMenuOpen = false;
    startersMenuOpen = false;
    suggestions.clear();
    graphSideScrollY = 0.0f;
    activeView = 1;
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

    // Left: Crisp vector logo + AI SEARCH + 27 Meetings | 7 Teams pill
    float padX = 18.0f;
    float logoSz = 26.0f;
    drawCrispVectorLogo(padX, (barH - logoSz) * 0.5f, logoSz);

    float brandX = padX + logoSz + 10.0f;
    float brandW = measureTextWidth(MyString("AI SEARCH"), 14, false, true);
    drawText(MyString("AI SEARCH"), brandX, 19.0f, 14, p.text, false, true);
    float brandRight = brandX + brandW;

    const CorpusStats& st = app.getStats();
    MyString badge = fmtInt(st.totalMeetings) + MyString(" Meetings | ") + fmtInt(app.getTeams().size()) + MyString(" Teams");
    float badgeW = measureTextWidth(badge, 10) + 18.0f;
    float badgeX = brandRight + 12.0f;
    drawPill(badge, badgeX, 16.0f, 24.0f, p.blueBg, p.border, p.blue, 10, 9.0f);
    logoRect = ClickRect(padX - 4.0f, 10.0f, (badgeX + badgeW) - padX + 8.0f, 36.0f);

    // Center: Search | Graph 2-tab pill switcher
    const char* tabLabels[2] = { "Search", "Graph" };
    float tabW[2] = {
        measureTextWidth(MyString(tabLabels[0]), 12, false, activeView == 0) + 32.0f,
        measureTextWidth(MyString(tabLabels[1]), 12, false, activeView == 1) + 32.0f
    };
    float totalTabsW = tabW[0] + tabW[1] + 8.0f;
    float tabX = maxF(badgeX + badgeW + 14.0f, (winWf - totalTabsW) * 0.5f);
    float tabY = 13.0f;
    float tabH = 30.0f;

    drawRoundedRect(tabX - 4.0f, tabY - 3.0f, totalTabsW + 8.0f, tabH + 6.0f, (tabH + 6.0f) * 0.5f,
                    p.surfaceAlt, p.border, 1.0f);

    for (int i = 0; i < 2; ++i) {
        ClickRect r(tabX, tabY, tabW[i], tabH);
        tabRects[i] = r;
        bool active = (activeView == i);
        bool hov = r.contains(mx, my);
        if (active || hov) {
            drawRoundedRect(r.x, r.y, r.w, r.h, tabH * 0.5f,
                            active ? p.surface : p.bg,
                            active ? p.coral : p.border, active ? 1.2f : 1.0f);
        }
        drawText(MyString(tabLabels[i]), r.x + 16.0f, r.y + 7.0f, 12,
                 active ? p.coral : (hov ? p.text : p.muted), false, active);
        tabX += tabW[i] + 8.0f;
    }

    // Right: Static status pill "Pure C++ RAG (Offline)" with emerald dot
    MyString statusLbl("Pure C++ RAG (Offline)");
    float statusW = measureTextWidth(statusLbl, 11) + 34.0f;
    float statusX = winWf - 18.0f - statusW;
    drawPill(statusLbl, statusX, 15.0f, 26.0f, p.greenBg, p.border, p.green, 11, 11.0f, true, p.green);
}

void GUIManager::drawComposerBar(const ThemePalette& p, float mx, float my,
                                 float colX, float colW, float compY, float compH) {
    MyString backLbl = MyString("< Back (") + fmtInt(app.getHistoryCount()) + MyString(")");
    MyString clearLbl("x Clear");
    MyString startersLbl("Starters");

    float startersW = measureTextWidth(startersLbl, 11, false, true) + 22.0f;
    float backW = measureTextWidth(backLbl, 11, false, true) + 22.0f;
    float clearW = measureTextWidth(clearLbl, 11, false, true) + 20.0f;

    float rightTotalW = startersW + 8.0f + backW + 8.0f + clearW;
    float barW = maxF(320.0f, colW - rightTotalW - 10.0f);
    composerBarRect = ClickRect(colX, compY, colW, compH);

    // Main input pill: [Team Scope v] | [Text Input] | [x] | [> Send]
    drawElevatedCard(colX, compY, barW, compH, compH * 0.5f, p.surface,
                     searchFocused ? p.coral : p.borderStrong, searchFocused ? 1.5f : 1.0f);

    MyString teamLbl = selectedTeamMode.equals("AUTO")
        ? MyString("AUTO v")
        : (selectedTeamMode.equals("ALL") ? MyString("ALL v") : (selectedTeamMode + MyString(" v")));
    float tdW = maxF(82.0f, measureTextWidth(teamLbl, 11, false, true) + 22.0f);
    teamDropRect = ClickRect(colX + 6.0f, compY + 6.0f, tdW, compH - 12.0f);
    drawRoundedRect(teamDropRect.x, teamDropRect.y, teamDropRect.w, teamDropRect.h, (compH - 12.0f) * 0.5f,
                    teamMenuOpen ? p.blueBg : p.surfaceAlt,
                    teamMenuOpen ? p.blue : p.border, 1.0f);
    drawText(teamLbl, teamDropRect.x + 11.0f, teamDropRect.y + 9.0f, 11,
             teamMenuOpen ? p.blue : p.text, false, true);

    float btnD = compH - 12.0f;
    searchBtnRect = ClickRect(colX + barW - btnD - 6.0f, compY + 6.0f, btnD, btnD);
    sf::CircleShape sendCirc(btnD * 0.5f);
    sendCirc.setFillColor(searchBtnRect.contains(mx, my) ? sf::Color(198, 62, 36) : p.coral);
    sendCirc.setPosition({searchBtnRect.x, searchBtnRect.y});
    window.draw(sendCirc);
    float goW = measureTextWidth(MyString(">"), 13, true, true);
    drawText(MyString(">"), searchBtnRect.x + (btnD - goW) * 0.5f, searchBtnRect.y + 8.0f, 13, sf::Color::White, true, true);

    float inX = teamDropRect.x + teamDropRect.w + 10.0f;
    float inRight = searchBtnRect.x - 8.0f;
    if (!inputBuffer.isEmpty()) {
        float cSz = 22.0f;
        inputClearIconRect = ClickRect(searchBtnRect.x - cSz - 8.0f, compY + (compH - cSz) * 0.5f, cSz, cSz);
        bool cHov = inputClearIconRect.contains(mx, my);
        drawRoundedRect(inputClearIconRect.x, inputClearIconRect.y, cSz, cSz, 11.0f, p.surfaceAlt,
                        cHov ? p.coral : p.border, 1.0f);
        drawText(MyString("x"), inputClearIconRect.x + 7.0f, inputClearIconRect.y + 3.0f, 11,
                 cHov ? p.coral : p.muted, true, true);
        inRight = inputClearIconRect.x - 8.0f;
    } else {
        inputClearIconRect = ClickRect();
    }

    float inW = maxF(60.0f, inRight - inX);
    inputRect = ClickRect(inX, compY + 4.0f, inW, compH - 8.0f);

    bool caretOn = (static_cast<int>(caretTimer * 2.0f) % 2 == 0);
    if (inputBuffer.isEmpty()) {
        if (searchFocused && caretOn) {
            sf::RectangleShape caret({2.0f, 17.0f});
            caret.setPosition({inX + 2.0f, compY + (compH - 17.0f) * 0.5f});
            caret.setFillColor(p.coral);
            window.draw(caret);
        }
        MyString ph = (inW >= 340.0f)
            ? MyString("Ask a question about the AMI meetings... (Tab: Trie autocomplete)")
            : MyString("Ask AMI meetings... (Tab: autocomplete)");
        drawText(ph, inX + 8.0f, compY + 15.0f, 12, p.muted);
    } else {
        MyString vis = inputBuffer;
        while (vis.length() > 4 && measureTextWidth(vis, 12) > inW - 10.0f) {
            vis = vis.substr(1, vis.length() - 1);
        }
        drawText(vis, inX + 2.0f, compY + 15.0f, 12, p.text);
        if (searchFocused && caretOn) {
            float cx = inX + 2.0f + measureTextWidth(vis, 12) + 2.0f;
            sf::RectangleShape caret({2.0f, 17.0f});
            caret.setPosition({cx, compY + (compH - 17.0f) * 0.5f});
            caret.setFillColor(p.coral);
            window.draw(caret);
        }
    }

    // Right-side Composer Utility Buttons: [x Clear] [< Back (N)] [Starters]
    float ux = colX + barW + 10.0f;

    clearChatBtnRect = ClickRect(ux, compY, clearW, compH);
    bool canClear = !app.getConversation().isEmpty() || !inputBuffer.isEmpty();
    bool clrHov = canClear && clearChatBtnRect.contains(mx, my);
    drawElevatedCard(clearChatBtnRect.x, clearChatBtnRect.y, clearChatBtnRect.w, clearChatBtnRect.h, compH * 0.5f,
                     clrHov ? p.coralBg : p.surface,
                     clrHov ? p.coral : p.border, 1.0f);
    drawText(clearLbl, clearChatBtnRect.x + 10.0f, clearChatBtnRect.y + 16.0f, 11,
             canClear ? (clrHov ? p.coral : p.text) : p.muted, false, true);
    ux += clearW + 8.0f;

    backBtnRect = ClickRect(ux, compY, backW, compH);
    bool canBack = app.getHistoryCount() > 0;
    bool backHov = canBack && backBtnRect.contains(mx, my);
    drawElevatedCard(backBtnRect.x, backBtnRect.y, backBtnRect.w, backBtnRect.h, compH * 0.5f,
                     backHov ? p.coralBg : p.surface,
                     backHov ? p.coral : p.border, 1.0f);
    drawText(backLbl, backBtnRect.x + 11.0f, backBtnRect.y + 16.0f, 11,
             canBack ? (backHov ? p.coral : p.text) : p.muted, false, true);
    ux += backW + 8.0f;

    startersToggleRect = ClickRect(ux, compY, startersW, compH);
    bool stHov = startersToggleRect.contains(mx, my);
    drawElevatedCard(startersToggleRect.x, startersToggleRect.y, startersToggleRect.w, startersToggleRect.h, compH * 0.5f,
                     startersMenuOpen ? p.blueBg : (stHov ? p.surfaceAlt : p.surface),
                     startersMenuOpen ? p.blue : (stHov ? p.blue : p.border),
                     startersMenuOpen ? 1.3f : 1.0f);
    drawText(startersLbl, startersToggleRect.x + 11.0f, startersToggleRect.y + 16.0f, 11,
             startersMenuOpen ? p.blue : (stHov ? p.blue : p.text), false, true);
}

void GUIManager::drawSearchTab(const ThemePalette& p, float mx, float my) {
    presetChipRects.clear();
    traceToggleRects.clear();
    traceEvidenceRects.clear();
    traceSpeakCtxRects.clear();
    traceStopCtxRects.clear();
    traceInspectGraphRects.clear();
    answerListenRects.clear();
    answerStopRects.clear();
    answerInspectGraphRects.clear();

    const float colW = minF(880.0f, static_cast<float>(winW) - 48.0f);
    const float colX = snapPx((static_cast<float>(winW) - colW) * 0.5f);
    const float compH = 48.0f;
    const float compY = static_cast<float>(winH) - compH - 16.0f;

    convViewTop = 64.0f;
    convViewBottom = compY - 12.0f;
    float viewH = maxF(120.0f, convViewBottom - convViewTop);

    const DynamicArray<ConversationTurn>& conv = app.getConversation();

    // 1. Empty State: Breathable Conversational Hero + 8 Starter Query Chips
    if (conv.isEmpty()) {
        conversationScrollY = 0.0f;
        conversationContentH = 0.0f;
        scrollToLatestPending = false;

        const DynamicArray<PresetQuery>& starters = app.getStarterQueries();
        int cols = 2;
        int rows = (starters.size() + cols - 1) / cols;
        float cardGap = 10.0f;
        float chipW = (colW - cardGap) * 0.5f;
        float chipH = 54.0f;
        float gridH = static_cast<float>(rows) * (chipH + cardGap);

        float heroH = 112.0f + gridH;
        float startY = convViewTop + maxF(18.0f, (viewH - heroH) * 0.36f);

        // Editorial Badge + Title + Subtitle
        MyString heroTag("PURE LOCAL C++ RAG  |  ZERO LLM POWER  |  27 AMI MEETINGS");
        float tagW = measureTextWidth(heroTag, 10) + 30.0f;
        drawPill(heroTag, colX + (colW - tagW) * 0.5f, startY, 24.0f,
                 p.greenBg, p.border, p.green, 10, 10.0f, true, p.green);

        MyString heroTitle("Grounded Meeting Memory Search");
        float titleW = measureTextWidth(heroTitle, 24, false, true);
        drawText(heroTitle, colX + (colW - titleW) * 0.5f, startY + 34.0f, 24, p.text, false, true);

        MyString heroSub("Ask about team decisions, cost trade-offs, or design choices across 8,739 transcript turns.");
        MyString wSub = wrapTextManual(heroSub, uiFont, 13, colW - 80.0f, false);
        float subW = measureTextWidth(wSub, 13);
        float subX = colX + maxF(20.0f, (colW - subW) * 0.5f);
        drawText(wSub, subX, startY + 70.0f, 13, p.muted);

        float chipsY = startY + 114.0f;
        drawText(MyString("STARTER QUERIES"), colX, chipsY - 20.0f, 10, p.muted, false, true);

        for (int i = 0; i < starters.size(); ++i) {
            int col = i % cols;
            int row = i / cols;
            float cx = colX + static_cast<float>(col) * (chipW + cardGap);
            float cy = chipsY + static_cast<float>(row) * (chipH + cardGap);
            ClickRect cr(cx, cy, chipW, chipH);
            presetChipRects.pushBack(cr);
            bool hov = cr.contains(mx, my);

            drawElevatedCard(cx, cy, chipW, chipH, 10.0f,
                             hov ? p.coralBg : p.surface,
                             hov ? p.coral : p.border, hov ? 1.3f : 1.0f);

            MyString scopeTag = starters[i].teamFilter.equalsIgnoreCase("AUTO")
                ? MyString("ALL")
                : starters[i].teamFilter;
            drawPill(scopeTag, cx + 12.0f, cy + 8.0f, 18.0f,
                     hov ? p.surface : p.blueBg, p.border, p.blue, 9, 7.0f);
            float scopeW = measureTextWidth(scopeTag, 9) + 18.0f;

            MyString lbl = truncateWithEllipsis(starters[i].label, 44);
            drawText(lbl, cx + 14.0f + scopeW, cy + 9.0f, 11, hov ? p.coral : p.text, false, true);

            MyString qPreview = truncateWithEllipsis(starters[i].query, 62);
            drawText(qPreview, cx + 12.0f, cy + 31.0f, 10, p.muted);
        }

        drawComposerBar(p, mx, my, colX, colW, compY, compH);
        return;
    }

    // 2. Active Conversation State: Measure Layout First for Accurate Single-Frame Scroll
    struct TurnMetrics {
        MyString wrappedQuestion;
        float qBubbleW;
        float qBubbleH;
        MyString traceBarText;
        float traceBarH;
        float expandedBodyH;
        MyString diagLine;
        DynamicArray<MyString> stepDetails;
        DynamicArray<MyString> hitBodies;
        DynamicArray<float> hitHeights;
        DynamicArray<MyString> ctxBodies;
        DynamicArray<float> ctxHeights;
        MyString wrappedHeadline;
        MyString wrappedProg;
        MyString wrappedCues;
        MyString wrappedNotice;
        float answerCardH;
        float totalTurnH;
        float topY;

        TurnMetrics()
            : qBubbleW(0.0f), qBubbleH(0.0f), traceBarH(32.0f), expandedBodyH(0.0f),
              stepDetails(4), hitBodies(10), hitHeights(10), ctxBodies(4), ctxHeights(4),
              answerCardH(0.0f), totalTurnH(0.0f), topY(0.0f) {}
    };

    DynamicArray<TurnMetrics> metrics(conv.size());
    float qMaxW = minF(colW * 0.76f, 640.0f);
    float totalH = 12.0f;

    for (int i = 0; i < conv.size(); ++i) {
        const ConversationTurn& t = conv[i];
        TurnMetrics tm;
        tm.topY = totalH;

        // A. Question Bubble
        tm.wrappedQuestion = wrapTextManual(t.question, uiFont, 13, qMaxW - 32.0f, false);
        float longestLineW = 140.0f;
        int qStart = 0;
        while (qStart <= tm.wrappedQuestion.length()) {
            int nl = tm.wrappedQuestion.findFrom("\n", qStart);
            MyString ln = (nl >= 0) ? tm.wrappedQuestion.substr(qStart, nl - qStart)
                                    : tm.wrappedQuestion.substr(qStart, tm.wrappedQuestion.length() - qStart);
            float lw = measureTextWidth(ln, 13);
            if (lw > longestLineW) longestLineW = lw;
            if (nl < 0) break;
            qStart = nl + 1;
        }
        MyString scopeHdr = MyString("YOU  |  Scope: ")
            + (t.requestedTeamMode.equalsIgnoreCase("AUTO")
                ? (MyString("AUTO -> ") + t.effectiveTeam)
                : t.effectiveTeam);
        float hdrW = measureTextWidth(scopeHdr, 10, false, true);
        tm.qBubbleW = clampF(maxF(longestLineW, hdrW) + 34.0f, 200.0f, qMaxW);
        tm.qBubbleH = 34.0f + static_cast<float>(countLines(tm.wrappedQuestion)) * 18.5f + 10.0f;

        // B. Collapsible Thinking / Retrieval Trace
        MyString arrow = t.traceExpanded ? MyString("[v]") : MyString("[>]");
        MyString statusTag = t.answer.hasSufficientEvidence ? MyString("Grounded") : MyString("Insufficient Evidence");
        tm.traceBarText = arrow + MyString(" Thinking & Retrieval Trace  |  ")
            + fmtDouble(t.trace.totalMs, 2) + MyString(" ms  |  ")
            + fmtInt(t.hits.size()) + MyString(t.hits.size() == 1 ? " hit  |  " : " hits  |  ")
            + statusTag;
        tm.traceBarH = 32.0f;

        if (t.traceExpanded) {
            float expH = 12.0f;

            // Pipeline Steps
            expH += 20.0f; // section header
            float stepDetailMaxW = colW - 170.0f;
            for (int s = 0; s < t.trace.steps.size(); ++s) {
                MyString wd = wrapTextManual(t.trace.steps[s].detail, monoFont, 10, stepDetailMaxW, false);
                tm.stepDetails.pushBack(wd);
                expH += 18.0f + static_cast<float>(countLines(wd)) * 14.0f + 4.0f;
            }

            // Diagnostics line
            const SearchDiagnostics& d = t.trace.diag;
            MyString modeStr = d.unknownScopeCode ? MyString("UNKNOWN_SCOPE")
                : (d.usedSubstringFallback ? MyString("SUBSTR")
                    : (d.usedOrFallback ? MyString("OR") : MyString("AND")));
            MyString idxStr = d.usedTeamPartition
                ? (MyString("TeamHash[") + t.effectiveTeam + MyString("]"))
                : MyString("GlobalHash");
            MyString dl = MyString("Diagnostics: ") + modeStr + MyString(" | ") + idxStr
                + MyString(" | coreCoverage=") + fmtInt(static_cast<int>(d.coreCoverage * 100.0 + 0.5))
                + MyString("% | scanned=") + fmtInt(d.scannedCorpusTurns);
            if (!d.missingTermsStr.isEmpty()) {
                dl.append(" | missing: ");
                dl.append(d.missingTermsStr);
            }
            if (!d.unknownScopeStr.isEmpty()) {
                dl.append(" | unknown: ");
                dl.append(d.unknownScopeStr);
            }
            tm.diagLine = wrapTextManual(dl, monoFont, 10, colW - 36.0f, false);
            expH += static_cast<float>(countLines(tm.diagLine)) * 14.5f + 12.0f;

            // Evidence Chunks (#1..#10)
            expH += 22.0f; // section header
            if (t.hits.isEmpty()) {
                expH += 26.0f;
            } else {
                for (int h = 0; h < t.hits.size() && h < 10; ++h) {
                    TurnNode* tn = t.hits[h].turn;
                    if (!tn) continue;
                    MyString wb = wrapTextManual(tn->text, uiFont, 11, colW - 58.0f, false);
                    float hh = 26.0f + static_cast<float>(countLines(wb)) * 15.5f + 8.0f;
                    tm.hitBodies.pushBack(wb);
                    tm.hitHeights.pushBack(hh);
                    expH += hh + 6.0f;
                }
            }

            // Inline [t-1, t, t+1] Context Window
            expH += 28.0f; // context header + buttons
            if (t.contextWindow.isEmpty()) {
                expH += 24.0f;
            } else {
                for (int c = 0; c < t.contextWindow.size(); ++c) {
                    TurnNode* ct = t.contextWindow[c];
                    if (!ct) continue;
                    MyString wc = wrapTextManual(ct->text, uiFont, 11, colW - 72.0f, false);
                    float ch = 26.0f + static_cast<float>(countLines(wc)) * 15.5f + 8.0f;
                    tm.ctxBodies.pushBack(wc);
                    tm.ctxHeights.pushBack(ch);
                    expH += ch + 6.0f;
                }
            }
            expH += 8.0f;
            tm.expandedBodyH = expH;
        }

        // C. Grounded Answer Card
        float bodyMaxW = colW - 44.0f;
        float ansH = 38.0f; // header row
        if (!t.answer.headlineSummary.isEmpty()) {
            tm.wrappedHeadline = wrapTextManual(t.answer.headlineSummary, uiFont, 13, bodyMaxW, false);
            ansH += static_cast<float>(countLines(tm.wrappedHeadline)) * 19.0f + 10.0f;
        }
        if (!t.answer.decisionProgression.isEmpty()) {
            tm.wrappedProg = wrapTextManual(t.answer.decisionProgression, uiFont, 12, bodyMaxW - 8.0f, false);
            ansH += 18.0f + static_cast<float>(countLines(tm.wrappedProg)) * 17.0f + 10.0f;
        }
        if (!t.answer.dialogueCues.isEmpty()) {
            tm.wrappedCues = wrapTextManual(t.answer.dialogueCues, uiFont, 12, bodyMaxW - 8.0f, false);
            ansH += 18.0f + static_cast<float>(countLines(tm.wrappedCues)) * 17.0f + 10.0f;
        }
        if (!t.answer.insufficientNotice.isEmpty()) {
            tm.wrappedNotice = wrapTextManual(t.answer.insufficientNotice, uiFont, 12, bodyMaxW - 22.0f, false);
            ansH += 16.0f + static_cast<float>(countLines(tm.wrappedNotice)) * 17.0f + 14.0f;
        }
        ansH += 36.0f; // action buttons footer
        tm.answerCardH = ansH;

        tm.totalTurnH = tm.qBubbleH + 8.0f + tm.traceBarH
            + (t.traceExpanded ? (6.0f + tm.expandedBodyH) : 0.0f)
            + 8.0f + tm.answerCardH;

        totalH += tm.totalTurnH + 22.0f;
        metrics.pushBack(tm);
    }

    conversationContentH = totalH + 10.0f;
    float maxScroll = maxF(0.0f, conversationContentH - viewH);
    if (scrollToLatestPending) {
        if (!metrics.isEmpty()) {
            const TurnMetrics& lastM = metrics[metrics.size() - 1];
            if (lastM.totalTurnH + 24.0f > viewH) {
                conversationScrollY = clampF(lastM.topY - 6.0f, 0.0f, maxScroll);
            } else {
                conversationScrollY = maxScroll;
            }
        } else {
            conversationScrollY = maxScroll;
        }
        scrollToLatestPending = false;
    } else {
        conversationScrollY = clampF(conversationScrollY, 0.0f, maxScroll);
    }

    // 3. Render Clipped Conversation Feed
    sf::View prevFeedView = pushClippedViewport(window, winW, winH, colX - 10.0f, convViewTop, colW + 20.0f, viewH);

    for (int i = 0; i < conv.size(); ++i) {
        const ConversationTurn& t = conv[i];
        const TurnMetrics& tm = metrics[i];
        float y = convViewTop + tm.topY - conversationScrollY;

        // Skip drawing turns completely outside viewport (still keep indices clean)
        if (y + tm.totalTurnH < convViewTop - 20.0f || y > convViewBottom + 20.0f) {
            continue;
        }

        // 1) Question Bubble (Right-aligned)
        float qx = colX + colW - tm.qBubbleW;
        drawElevatedCard(qx, y, tm.qBubbleW, tm.qBubbleH, 14.0f, p.coralBg, p.coral, 1.1f);
        MyString scopeHdr = MyString("YOU  |  Scope: ")
            + (t.requestedTeamMode.equalsIgnoreCase("AUTO")
                ? (MyString("AUTO -> ") + t.effectiveTeam)
                : t.effectiveTeam);
        drawText(scopeHdr, qx + 15.0f, y + 8.0f, 10, p.coral, false, true);
        drawText(tm.wrappedQuestion, qx + 15.0f, y + 26.0f, 13, p.text);
        y += tm.qBubbleH + 8.0f;

        // 2) Collapsible Inline Thinking / Retrieval Trace
        bool trHov = ClickRect(colX, y, colW, tm.traceBarH).contains(mx, my)
                     && my >= convViewTop && my <= convViewBottom;
        sf::Color traceBorder = t.answer.hasSufficientEvidence
            ? (trHov ? p.blue : p.borderStrong)
            : (trHov ? p.amber : p.amber);
        sf::Color traceBg = t.traceExpanded ? p.blueBg : (trHov ? p.surfaceAlt : p.surface);
        drawRoundedRect(colX, y, colW, tm.traceBarH, 10.0f, traceBg, traceBorder, 1.0f);

        sf::Color traceTextCol = t.answer.hasSufficientEvidence ? p.blue : p.amber;
        drawText(tm.traceBarText, colX + 14.0f, y + 8.0f, 11, traceTextCol, false, true);

        MyString hintLbl = t.traceExpanded ? MyString("Click to collapse") : MyString("Click to inspect trace");
        float hw = measureTextWidth(hintLbl, 10);
        drawText(hintLbl, colX + colW - hw - 14.0f, y + 9.0f, 10, p.muted);

        ClickRect clippedTraceHdr = clipClickRect(ClickRect(colX, y, colW, tm.traceBarH), convViewTop, convViewBottom);
        if (clippedTraceHdr.h > 0.0f) {
            traceToggleRects.pushBack(ConvHitRect(i, -1, clippedTraceHdr));
        }
        y += tm.traceBarH;

        if (t.traceExpanded) {
            y += 6.0f;
            float ey = y;
            drawElevatedCard(colX, ey, colW, tm.expandedBodyH, 12.0f, p.surface, p.borderStrong, 1.0f);
            float iy = ey + 12.0f;

            // Section A: Genuine QPC Trace Steps
            drawText(MyString("PIPELINE STEPS (GENUINE QPC TIMINGS)"), colX + 16.0f, iy, 10, p.blue, false, true);
            iy += 20.0f;
            for (int s = 0; s < t.trace.steps.size() && s < tm.stepDetails.size(); ++s) {
                const TraceStep& st = t.trace.steps[s];
                drawText(st.stageName, colX + 16.0f, iy, 11, p.text, false, true);
                MyString msStr = fmtDouble(st.durationMs, 3) + MyString(" ms");
                float msw = measureTextWidth(msStr, 10, true, true);
                drawText(msStr, colX + colW - msw - 16.0f, iy + 1.0f, 10, p.green, true, true);
                drawText(tm.stepDetails[s], colX + 26.0f, iy + 17.0f, 10, p.muted, true);
                iy += 18.0f + static_cast<float>(countLines(tm.stepDetails[s])) * 14.0f + 4.0f;
            }

            // Section B: Diagnostics Summary
            drawText(tm.diagLine, colX + 16.0f, iy, 10,
                     t.trace.diag.hasSufficientEvidence ? p.muted : p.amber, true);
            iy += static_cast<float>(countLines(tm.diagLine)) * 14.5f + 12.0f;

            // Section C: Clickable Matched Evidence Chunks
            MyString evHdr = MyString("MATCHED EVIDENCE CHUNKS (") + fmtInt(t.hits.size()) + MyString(")");
            drawText(evHdr, colX + 16.0f, iy, 10, p.muted, false, true);
            iy += 22.0f;

            if (t.hits.isEmpty()) {
                drawText(MyString("No matching transcript turns met the retrieval criteria."),
                         colX + 16.0f, iy, 11, p.muted);
                iy += 26.0f;
            } else {
                int bodyIdx = 0;
                for (int h = 0; h < t.hits.size() && h < 10 && bodyIdx < tm.hitBodies.size(); ++h) {
                    const SearchResult& r = t.hits[h];
                    TurnNode* tn = r.turn;
                    if (!tn) continue;
                    float hh = tm.hitHeights[bodyIdx];
                    ClickRect hr(colX + 14.0f, iy, colW - 28.0f, hh);
                    bool isSel = (h == t.selectedHitIdx);
                    bool hHov = hr.contains(mx, my) && my >= convViewTop && my <= convViewBottom;

                    drawRoundedRect(hr.x, hr.y, hr.w, hr.h, 8.0f,
                                    isSel ? p.coralBg : (hHov ? p.surfaceAlt : p.bg),
                                    isSel ? p.coral : (hHov ? p.borderStrong : p.border),
                                    isSel ? 1.4f : 1.0f);

                    MyString rankTag = MyString("#") + fmtInt(h + 1) + MyString("  ")
                        + tn->meetingId + MyString(" | ") + tn->timestamp + MyString(" | ")
                        + tn->speaker + MyString(" [") + tn->speakerRole + MyString("]");
                    drawText(rankTag, hr.x + 10.0f, hr.y + 6.0f, 10, isSel ? p.coral : p.blue, false, true);

                    MyString matchKind = r.isSubstringHit ? MyString("SUBSTR") : (r.isAndMatch ? MyString("AND") : MyString("OR"));
                    MyString scoreTag = matchKind + MyString("  ") + fmtDouble(r.finalScore, 2);
                    float stw = measureTextWidth(scoreTag, 10, true);
                    drawText(scoreTag, hr.x + hr.w - stw - 10.0f, hr.y + 6.0f, 10,
                             r.isAndMatch ? p.green : p.muted, true);

                    drawText(tm.hitBodies[bodyIdx], hr.x + 10.0f, hr.y + 23.0f, 11, p.text);

                    ClickRect clippedHit = clipClickRect(hr, convViewTop, convViewBottom);
                    if (clippedHit.h > 0.0f) {
                        traceEvidenceRects.pushBack(ConvHitRect(i, h, clippedHit));
                    }

                    iy += hh + 6.0f;
                    ++bodyIdx;
                }
            }

            // Section D: Inline [t-1, t, t+1] Context Preview + Speak Context / Inspect in Graph
            drawText(MyString("CONTEXT WINDOW [t-1, t, t+1] (DOUBLY LINKED LIST)"), colX + 16.0f, iy + 2.0f, 10, p.blue, false, true);

            float bx = colX + colW - 14.0f;
            if (!t.hits.isEmpty()) {
                MyString gLbl("Inspect in Graph ->");
                float gw = measureTextWidth(gLbl, 10) + 18.0f;
                bx -= gw;
                ClickRect gr(bx, iy - 2.0f, gw, 22.0f);
                drawPill(gLbl, gr.x, gr.y, gr.h,
                         gr.contains(mx, my) ? p.coralBg : p.surfaceAlt,
                         gr.contains(mx, my) ? p.coral : p.border, p.coral, 10, 9.0f);
                ClickRect clippedGr = clipClickRect(gr, convViewTop, convViewBottom);
                if (clippedGr.h > 0.0f) {
                    traceInspectGraphRects.pushBack(ConvHitRect(i, t.selectedHitIdx, clippedGr));
                }
                bx -= 6.0f;
            }
            if (!t.contextWindow.isEmpty()) {
                MyString stLbl("Stop");
                float stW = measureTextWidth(stLbl, 10) + 16.0f;
                bx -= stW;
                ClickRect sr(bx, iy - 2.0f, stW, 22.0f);
                drawPill(stLbl, sr.x, sr.y, sr.h, p.surfaceAlt, p.border,
                         app.isSpeaking() ? p.red : p.muted, 10, 8.0f);
                ClickRect clippedSr = clipClickRect(sr, convViewTop, convViewBottom);
                if (clippedSr.h > 0.0f) {
                    traceStopCtxRects.pushBack(ConvHitRect(i, t.selectedHitIdx, clippedSr));
                }
                bx -= 6.0f;

                MyString spLbl("Speak Context");
                float spW = measureTextWidth(spLbl, 10) + 18.0f;
                bx -= spW;
                ClickRect spr(bx, iy - 2.0f, spW, 22.0f);
                drawPill(spLbl, spr.x, spr.y, spr.h,
                         spr.contains(mx, my) ? p.blueBg : p.surfaceAlt,
                         spr.contains(mx, my) ? p.blue : p.border, p.blue, 10, 9.0f);
                ClickRect clippedSpr = clipClickRect(spr, convViewTop, convViewBottom);
                if (clippedSpr.h > 0.0f) {
                    traceSpeakCtxRects.pushBack(ConvHitRect(i, t.selectedHitIdx, clippedSpr));
                }
            }
            iy += 28.0f;

            if (t.contextWindow.isEmpty()) {
                drawText(MyString("No context window turns available."), colX + 16.0f, iy, 11, p.muted);
                iy += 24.0f;
            } else {
                TurnNode* selTn = (t.selectedHitIdx >= 0 && t.selectedHitIdx < t.hits.size())
                    ? t.hits[t.selectedHitIdx].turn
                    : nullptr;
                int cIdx = 0;
                for (int c = 0; c < t.contextWindow.size() && cIdx < tm.ctxBodies.size(); ++c) {
                    TurnNode* ct = t.contextWindow[c];
                    if (!ct) continue;
                    float ch = tm.ctxHeights[cIdx];
                    bool isMatch = (selTn && ct->turnId == selTn->turnId);
                    MyString badgeLbl = isMatch ? MyString("t  MATCH")
                        : ((selTn && ct->turnId < selTn->turnId) ? MyString("t-1  PREV") : MyString("t+1  NEXT"));
                    sf::Color accent = isMatch ? p.coral : p.blue;
                    sf::Color cardBg = isMatch ? p.coralBg : p.blueBg;

                    float cxCard = colX + 14.0f;
                    float cwCard = colW - 28.0f;
                    drawRoundedRect(cxCard, iy, cwCard, ch, 8.0f, cardBg, accent, isMatch ? 1.3f : 1.0f);

                    sf::RectangleShape bar({3.0f, ch - 10.0f});
                    bar.setPosition({cxCard + 5.0f, iy + 5.0f});
                    bar.setFillColor(accent);
                    window.draw(bar);

                    drawPill(badgeLbl, cxCard + 14.0f, iy + 5.0f, 18.0f, p.surface, accent, accent, 9, 6.0f);
                    float bw = measureTextWidth(badgeLbl, 9) + 14.0f;
                    MyString meta = ct->meetingId + MyString(" | ") + ct->timestamp + MyString(" | ")
                        + ct->speaker + MyString(" [") + ct->speakerRole + MyString("]");
                    drawText(truncateWithEllipsis(meta, 64), cxCard + 18.0f + bw, iy + 7.0f, 10, p.muted, false, isMatch);
                    drawText(tm.ctxBodies[cIdx], cxCard + 14.0f, iy + 24.0f, 11, p.text);

                    iy += ch + 6.0f;
                    ++cIdx;
                }
            }

            y = ey + tm.expandedBodyH;
        }

        y += 8.0f;

        // 3) Grounded Answer Card (Left-aligned)
        bool grounded = t.answer.hasSufficientEvidence;
        sf::Color cardAccent = grounded ? p.green : p.amber;
        sf::Color cardBorder = grounded ? p.border : p.amber;
        drawElevatedCard(colX, y, colW, tm.answerCardH, 12.0f, p.surface, cardBorder, grounded ? 1.0f : 1.2f);

        // Left accent strip
        sf::RectangleShape leftStrip({4.0f, tm.answerCardH - 16.0f});
        leftStrip.setPosition({colX + 6.0f, y + 8.0f});
        leftStrip.setFillColor(cardAccent);
        window.draw(leftStrip);

        // Card header
        MyString ansBadge = grounded ? MyString("Grounded Pure-C++ Answer") : MyString("Insufficient Evidence");
        drawPill(ansBadge, colX + 18.0f, y + 10.0f, 22.0f,
                 grounded ? p.greenBg : p.amberBg, p.border, cardAccent, 10, 9.0f, true, cardAccent);

        MyString citeMeta = MyString("Scope: ") + t.effectiveTeam + MyString("  |  ")
            + fmtInt(t.answer.citations.size()) + MyString(" citations");
        float cmw = measureTextWidth(citeMeta, 10, true);
        drawText(citeMeta, colX + colW - cmw - 16.0f, y + 14.0f, 10, p.muted, true);

        float ay = y + 40.0f;
        if (!tm.wrappedHeadline.isEmpty()) {
            drawText(tm.wrappedHeadline, colX + 20.0f, ay, 13, p.text);
            ay += static_cast<float>(countLines(tm.wrappedHeadline)) * 19.0f + 10.0f;
        }
        if (!tm.wrappedProg.isEmpty()) {
            drawText(MyString("DECISION PROGRESSION"), colX + 20.0f, ay, 10, p.green, false, true);
            ay += 18.0f;
            drawText(tm.wrappedProg, colX + 24.0f, ay, 12, p.text);
            ay += static_cast<float>(countLines(tm.wrappedProg)) * 17.0f + 10.0f;
        }
        if (!tm.wrappedCues.isEmpty()) {
            drawText(MyString("DIALOGUE CUES [t-1, t, t+1]"), colX + 20.0f, ay, 10, p.blue, false, true);
            ay += 18.0f;
            drawText(tm.wrappedCues, colX + 24.0f, ay, 12, p.text);
            ay += static_cast<float>(countLines(tm.wrappedCues)) * 17.0f + 10.0f;
        }
        if (!tm.wrappedNotice.isEmpty()) {
            float nh = 12.0f + static_cast<float>(countLines(tm.wrappedNotice)) * 17.0f + 8.0f;
            drawRoundedRect(colX + 20.0f, ay, colW - 38.0f, nh, 8.0f, p.amberBg, p.amber, 1.0f);
            drawText(tm.wrappedNotice, colX + 30.0f, ay + 8.0f, 12, p.text);
            ay += nh + 8.0f;
        }

        // Card footer action row: Listen | Stop | Inspect in Graph ->
        float footY = y + tm.answerCardH - 32.0f;
        float ax = colX + 20.0f;

        MyString lisLbl = app.isSpeaking() ? MyString("Speaking...") : MyString("Listen");
        float lisW = measureTextWidth(lisLbl, 10) + 18.0f;
        ClickRect lisRect(ax, footY, lisW, 22.0f);
        bool lisHov = lisRect.contains(mx, my) && my >= convViewTop && my <= convViewBottom;
        drawPill(lisLbl, lisRect.x, lisRect.y, lisRect.h,
                 lisHov ? p.blueBg : p.surfaceAlt,
                 lisHov ? p.blue : p.border, p.blue, 10, 9.0f);
        ClickRect clippedLis = clipClickRect(lisRect, convViewTop, convViewBottom);
        if (clippedLis.h > 0.0f) answerListenRects.pushBack(ConvHitRect(i, -1, clippedLis));
        ax += lisW + 6.0f;

        MyString stpLbl("Stop");
        float stpW = measureTextWidth(stpLbl, 10) + 16.0f;
        ClickRect stpRect(ax, footY, stpW, 22.0f);
        bool stpHov = stpRect.contains(mx, my) && my >= convViewTop && my <= convViewBottom;
        drawPill(stpLbl, stpRect.x, stpRect.y, stpRect.h, p.surfaceAlt,
                 stpHov ? p.red : p.border, app.isSpeaking() ? p.red : p.muted, 10, 8.0f);
        ClickRect clippedStp = clipClickRect(stpRect, convViewTop, convViewBottom);
        if (clippedStp.h > 0.0f) answerStopRects.pushBack(ConvHitRect(i, -1, clippedStp));

        if (!t.hits.isEmpty() || !t.answer.citations.isEmpty()) {
            MyString gLbl("Inspect in Graph ->");
            float gw = measureTextWidth(gLbl, 10) + 20.0f;
            ClickRect gRect(colX + colW - gw - 16.0f, footY, gw, 22.0f);
            bool gHov = gRect.contains(mx, my) && my >= convViewTop && my <= convViewBottom;
            drawPill(gLbl, gRect.x, gRect.y, gRect.h,
                     gHov ? p.coralBg : p.surfaceAlt,
                     gHov ? p.coral : p.border, p.coral, 10, 10.0f);
            ClickRect clippedG = clipClickRect(gRect, convViewTop, convViewBottom);
            if (clippedG.h > 0.0f) answerInspectGraphRects.pushBack(ConvHitRect(i, -1, clippedG));
        }
    }

    window.setView(prevFeedView);

    // Subtle scroll indicator bar if content overflows
    if (conversationContentH > viewH + 4.0f) {
        float barX = colX + colW + 6.0f;
        float ratio = viewH / conversationContentH;
        float thumbH = maxF(28.0f, viewH * ratio);
        float frac = (maxScroll > 0.0f) ? (conversationScrollY / maxScroll) : 0.0f;
        float thumbY = convViewTop + frac * (viewH - thumbH);
        drawRoundedRect(barX, convViewTop, 4.0f, viewH, 2.0f, p.surfaceAlt, sf::Color::Transparent, 0.0f);
        drawRoundedRect(barX, thumbY, 4.0f, thumbH, 2.0f, p.borderStrong, sf::Color::Transparent, 0.0f);
    }

    // 4. Sticky Bottom Composer Bar
    drawComposerBar(p, mx, my, colX, colW, compY, compH);
}

void GUIManager::drawGraphTab(const ThemePalette& p, float mx, float my) {
    ensureGraphLayout();

    graphNodeRects.clear();
    graphNodeIds.clear();
    graphConnRects.clear();
    graphConnIds.clear();
    graphRecRects.clear();
    graphRecIds.clear();
    graphFilterTeamRects.clear();
    hoveredGraphNodeIdx = -1;

    const WeightedGraph& graph = app.getGraph();
    int nodeCount = graph.getNodeCount();
    const DynamicArray<GraphRec>& recs = app.getGraphRecommendations();
    const DynamicArray<int>& dTrail = app.getDijkstraTrail();

    TurnNode* sel = app.getSelectedTurn();
    int inspectedIdx = (sel && sel->meetingIdx >= 0 && sel->meetingIdx < nodeCount)
        ? sel->meetingIdx : 0;

    // 1. Deduplicate all undirected pairs (min(u,v), max(u,v)) across graph.getNode(u).adj
    DynamicArray<DedupGraphEdge> allEdges(nodeCount * 4);
    for (int u = 0; u < nodeCount; ++u) {
        const MeetingNode& mn = graph.getNode(u);
        for (int e = 0; e < mn.adj.size(); ++e) {
            int v = mn.adj[e].targetIdx;
            if (v < 0 || v >= nodeCount || v == u) continue;
            int lo = (u < v) ? u : v;
            int hi = (u < v) ? v : u;
            MyString cleanedT = cleanTopicLabel(mn.adj[e].sharedTopics);

            int found = -1;
            for (int k = 0; k < allEdges.size(); ++k) {
                if (allEdges[k].u == lo && allEdges[k].v == hi) {
                    found = k;
                    break;
                }
            }
            if (found < 0) {
                DedupGraphEdge de;
                de.u = lo;
                de.v = hi;
                de.weight = mn.adj[e].weight;
                de.topics = cleanedT;
                allEdges.pushBack(de);
            } else {
                if (mn.adj[e].weight > allEdges[found].weight) {
                    allEdges[found].weight = mn.adj[e].weight;
                }
                if (allEdges[found].topics.isEmpty() && !cleanedT.isEmpty()) {
                    allEdges[found].topics = cleanedT;
                }
            }
        }
    }

    auto nodeMatchesTeamFilter = [&](int idx) -> bool {
        if (selectedGraphTeam.equalsIgnoreCase("ALL")) return true;
        if (idx < 0 || idx >= nodeCount) return false;
        return graph.getNode(idx).teamId.equalsIgnoreCase(selectedGraphTeam);
    };

    int visibleNodeCount = 0;
    for (int i = 0; i < nodeCount; ++i) {
        if (nodeMatchesTeamFilter(i)) ++visibleNodeCount;
    }

    int visibleEdgeCount = 0;
    for (int k = 0; k < allEdges.size(); ++k) {
        if (allEdges[k].weight < minGraphWeight) continue;
        if (!selectedGraphTeam.equalsIgnoreCase("ALL")) {
            if (!nodeMatchesTeamFilter(allEdges[k].u) && !nodeMatchesTeamFilter(allEdges[k].v)) {
                continue;
            }
        }
        ++visibleEdgeCount;
    }

    // 2. Responsive 2-Row Toolbar (1024x720 safe)
    const float pad = 16.0f;
    const float barTop = 56.0f + 10.0f;
    const float barW = static_cast<float>(winW) - pad * 2.0f;
    const float barH = 76.0f;
    drawElevatedCard(pad, barTop, barW, barH, 12.0f, p.surface, p.border, 1.0f);

    // Row 1: Title + Team Filter Chips (ALL + 7 Teams)
    float r1Y = barTop + 9.0f;
    drawText(MyString("Semantic Graph Explorer"), pad + 14.0f, r1Y + 4.0f, 13, p.text, false, true);

    float chipX = pad + 14.0f + measureTextWidth(MyString("Semantic Graph Explorer"), 13, false, true) + 18.0f;
    for (int i = 0; i < graphFilterTeamLabels.size(); ++i) {
        const MyString& lbl = graphFilterTeamLabels[i];
        float cw = measureTextWidth(lbl, 10, true, true) + 16.0f;
        ClickRect cr(chipX, r1Y, cw, 24.0f);
        graphFilterTeamRects.pushBack(cr);
        bool act = selectedGraphTeam.equalsIgnoreCase(lbl);
        bool hov = cr.contains(mx, my);
        drawRoundedRect(cr.x, cr.y, cr.w, cr.h, 12.0f,
                        act ? p.coralBg : (hov ? p.surfaceAlt : p.bg),
                        act ? p.coral : (hov ? p.blue : p.border), act ? 1.2f : 1.0f);
        drawText(lbl, cr.x + 8.0f, cr.y + 5.0f, 10,
                 act ? p.coral : (hov ? p.blue : p.text), true, act);
        chipX += cw + 6.0f;
    }

    // Row 2: Min Edge Weight Pills + Zoom Controls + Counter + Hint
    float r2Y = barTop + 42.0f;
    float wx = pad + 14.0f;
    drawText(MyString("Min Weight:"), wx, r2Y + 5.0f, 10, p.muted, false, true);
    wx += measureTextWidth(MyString("Min Weight:"), 10, false, true) + 8.0f;

    const char* wLabels[4] = { "All (>=0)", ">=15", ">=25", ">=35" };
    for (int i = 0; i < 4; ++i) {
        MyString wl(wLabels[i]);
        float ww = measureTextWidth(wl, 10) + 20.0f;
        ClickRect wr(wx, r2Y, ww, 24.0f);
        graphWeightRects[i] = wr;
        bool act = absF(static_cast<float>(minGraphWeight - graphWeightValues[i])) < 0.1f;
        bool hov = wr.contains(mx, my);
        drawRoundedRect(wr.x, wr.y, wr.w, wr.h, 12.0f,
                        act ? p.blueBg : (hov ? p.surfaceAlt : p.bg),
                        act ? p.blue : p.border, act ? 1.2f : 1.0f);
        drawText(wl, wr.x + 10.0f, wr.y + 5.0f, 10, act ? p.blue : p.text, false, act);
        wx += ww + 6.0f;
    }

    wx += 10.0f;
    drawText(MyString("Zoom:"), wx, r2Y + 5.0f, 10, p.muted, false, true);
    wx += measureTextWidth(MyString("Zoom:"), 10, false, true) + 6.0f;

    graphZoomOutRect = ClickRect(wx, r2Y, 26.0f, 24.0f);
    drawRoundedRect(graphZoomOutRect.x, graphZoomOutRect.y, 26.0f, 24.0f, 8.0f,
                    graphZoomOutRect.contains(mx, my) ? p.surfaceAlt : p.bg, p.border, 1.0f);
    drawText(MyString("-"), wx + 9.0f, r2Y + 4.0f, 11, p.text, true, true);
    wx += 30.0f;

    graphZoomResetRect = ClickRect(wx, r2Y, 48.0f, 24.0f);
    drawRoundedRect(graphZoomResetRect.x, graphZoomResetRect.y, 48.0f, 24.0f, 8.0f,
                    graphZoomResetRect.contains(mx, my) ? p.surfaceAlt : p.bg, p.border, 1.0f);
    drawText(MyString("Reset"), wx + 8.0f, r2Y + 5.0f, 10, p.text, false, false);
    wx += 52.0f;

    graphZoomInRect = ClickRect(wx, r2Y, 26.0f, 24.0f);
    drawRoundedRect(graphZoomInRect.x, graphZoomInRect.y, 26.0f, 24.0f, 8.0f,
                    graphZoomInRect.contains(mx, my) ? p.surfaceAlt : p.bg, p.border, 1.0f);
    drawText(MyString("+"), wx + 8.0f, r2Y + 4.0f, 11, p.text, true, true);
    wx += 32.0f;

    MyString zoomPct = fmtInt(static_cast<int>(graphZoom * 100.0f + 0.5f)) + MyString("%");
    drawPill(zoomPct, wx, r2Y + 1.0f, 22.0f, p.surfaceAlt, p.border, p.text, 10, 8.0f);
    wx += measureTextWidth(zoomPct, 10) + 22.0f;

    MyString cntStr = fmtInt(visibleNodeCount) + MyString(" nodes | ") + fmtInt(visibleEdgeCount) + MyString(" edges");
    drawText(cntStr, wx + 6.0f, r2Y + 5.0f, 10, p.blue, true, true);

    MyString hintStr = (winW >= 1220)
        ? MyString("Drag pan | Scroll zoom | Click inspect | Right-click Dijkstra")
        : MyString("Drag pan | Scroll zoom | Click inspect");
    float hintW = measureTextWidth(hintStr, 10);
    float hintX = pad + barW - hintW - 14.0f;
    if (hintX > wx + measureTextWidth(cntStr, 10, true, true) + 18.0f) {
        drawText(hintStr, hintX, r2Y + 5.0f, 10, p.muted);
    }

    // 3. Split Geometry: Canvas Left + Inspector Sidebar Right
    const float contentTop = barTop + barH + 10.0f;
    const float contentH = maxF(240.0f, static_cast<float>(winH) - contentTop - 14.0f);
    graphSideW = minF(360.0f, maxF(300.0f, static_cast<float>(winW) * 0.29f));
    float canvasW = static_cast<float>(winW) - graphSideW - pad * 3.0f;
    float canvasX = pad;
    graphSideX = canvasX + canvasW + pad;
    graphCanvasRect = ClickRect(canvasX, contentTop, canvasW, contentH);

    // 4. Viewport-Clipped Interactive Graph Canvas
    drawElevatedCard(canvasX, contentTop, canvasW, contentH, 14.0f, p.surface, p.border, 1.0f);

    float baseScale = minF((canvasW - 56.0f) / 860.0f, (contentH - 68.0f) / 520.0f);
    baseScale = clampF(baseScale, 0.45f, 1.35f);
    float totalScale = baseScale * graphZoom;
    float canvasMidX = canvasX + canvasW * 0.5f;
    float canvasMidY = contentTop + contentH * 0.5f;

    auto toScreenX = [&](float vx) -> float { return canvasMidX + graphPanX + vx * totalScale; };
    auto toScreenY = [&](float vy) -> float { return canvasMidY + graphPanY + vy * totalScale; };

    DynamicArray<float> scrX(nodeCount);
    DynamicArray<float> scrY(nodeCount);
    for (int i = 0; i < nodeCount; ++i) {
        scrX.pushBack(toScreenX(layoutNodeX[i]));
        scrY.pushBack(toScreenY(layoutNodeY[i]));
    }

    sf::View prevCanvasView = pushClippedViewport(window, winW, winH,
                                                  canvasX + 2.0f, contentTop + 2.0f,
                                                  canvasW - 4.0f, contentH - 4.0f);

    // Draw 7 Team Cluster Backdrops
    DynamicArray<ClickRect> clusterLabelRects(8);
    float clRad = 100.0f * totalScale;
    for (int t = 0; t < layoutTeamNames.size(); ++t) {
        bool teamMatch = selectedGraphTeam.equalsIgnoreCase("ALL") || selectedGraphTeam.equalsIgnoreCase(layoutTeamNames[t]);
        float tcx = toScreenX(layoutTeamCenterX[t]);
        float tcy = toScreenY(layoutTeamCenterY[t]);

        sf::CircleShape halo(clRad, 48);
        sf::Color fillC = teamMatch ? sf::Color(246, 244, 239, 175) : sf::Color(246, 244, 239, 70);
        sf::Color outC = teamMatch
            ? (selectedGraphTeam.equalsIgnoreCase(layoutTeamNames[t]) ? sf::Color(224, 79, 51, 130) : sf::Color(214, 210, 200, 170))
            : sf::Color(223, 219, 210, 70);
        halo.setFillColor(fillC);
        halo.setOutlineColor(outC);
        halo.setOutlineThickness(1.2f);
        halo.setPosition({tcx - clRad, tcy - clRad});
        window.draw(halo);

        MyString tLbl = layoutTeamNames[t];
        float lw = measureTextWidth(tLbl, 10, true, true) + 14.0f;
        clusterLabelRects.pushBack(ClickRect(tcx - lw * 0.5f, tcy - clRad + 4.0f, lw, 17.0f));
    }

    auto isDijkstraEdge = [&](int u, int v) -> bool {
        for (int i = 0; i + 1 < dTrail.size(); ++i) {
            if ((dTrail[i] == u && dTrail[i + 1] == v) || (dTrail[i] == v && dTrail[i + 1] == u)) return true;
        }
        return false;
    };

    const double PI = 3.14159265358979323846;

    // Draw Deduplicated Edges (Normal -> Incident to Inspected -> Dijkstra Path)
    for (int pass = 0; pass < 3; ++pass) {
        for (int k = 0; k < allEdges.size(); ++k) {
            int u = allEdges[k].u;
            int v = allEdges[k].v;
            bool isPath = isDijkstraEdge(u, v);
            bool touchesInsp = (u == inspectedIdx || v == inspectedIdx);

            if (pass == 0 && (isPath || touchesInsp)) continue;
            if (pass == 1 && (isPath || !touchesInsp)) continue;
            if (pass == 2 && !isPath) continue;

            if (allEdges[k].weight < minGraphWeight && !isPath) continue;

            bool matchesFilter = selectedGraphTeam.equalsIgnoreCase("ALL")
                || nodeMatchesTeamFilter(u) || nodeMatchesTeamFilter(v);

            float x1 = scrX[u], y1 = scrY[u];
            float x2 = scrX[v], y2 = scrY[v];
            float dx = x2 - x1, dy = y2 - y1;
            float len = std::sqrt(dx * dx + dy * dy);
            if (len < 1.0f) continue;

            float thick = isPath ? 3.2f : (touchesInsp ? 2.0f : 1.1f);
            sf::Color eCol = isPath ? p.amber : (touchesInsp ? p.blue : p.borderStrong);
            if (!matchesFilter && !isPath) {
                eCol.a = 58;
            } else if (!isPath && !touchesInsp) {
                eCol.a = 155;
            } else if (isPath && allEdges[k].weight < minGraphWeight) {
                eCol.a = 175;
            }

            sf::RectangleShape seg({len, thick});
            seg.setOrigin({0.0f, thick * 0.5f});
            seg.setPosition({x1, y1});
            seg.setRotation(sf::degrees(static_cast<float>(std::atan2(dy, dx) * 180.0 / PI)));
            seg.setFillColor(eCol);
            window.draw(seg);
        }
    }

    // Draw Team Cluster Title Pills above edges so lines don't strike through team labels
    for (int t = 0; t < layoutTeamNames.size() && t < clusterLabelRects.size(); ++t) {
        bool teamMatch = selectedGraphTeam.equalsIgnoreCase("ALL") || selectedGraphTeam.equalsIgnoreCase(layoutTeamNames[t]);
        const ClickRect& cr = clusterLabelRects[t];
        sf::Color bgC = sf::Color(255, 255, 255, teamMatch ? 236 : 120);
        sf::Color brC = selectedGraphTeam.equalsIgnoreCase(layoutTeamNames[t]) ? p.coral : p.border;
        if (!teamMatch) brC.a = 100;
        drawRoundedRect(cr.x, cr.y, cr.w, cr.h, 8.5f, bgC, brC, 1.0f);
        sf::Color lblCol = selectedGraphTeam.equalsIgnoreCase(layoutTeamNames[t]) ? p.coral : p.muted;
        if (!teamMatch) lblCol.a = 95;
        drawText(layoutTeamNames[t], cr.x + 7.0f, cr.y + 2.0f, 10, lblCol, true, true);
    }

    // Compute node radius early for overlap-free edge badge placement
    float baseNodeR = clampF(21.0f * clampF(totalScale, 0.72f, 1.25f), 16.0f, 26.0f);

    // Subtle non-overlapping weight badges on Dijkstra path and inspected node's edges
    DynamicArray<ClickRect> placedEdgeLabels(16);
    static const float kLabelT[5] = { 0.50f, 0.34f, 0.66f, 0.24f, 0.76f };
    for (int k = 0; k < allEdges.size(); ++k) {
        int u = allEdges[k].u;
        int v = allEdges[k].v;
        bool isPath = isDijkstraEdge(u, v);
        bool touchesInsp = (u == inspectedIdx || v == inspectedIdx);
        if (!isPath && !touchesInsp) continue;
        if (allEdges[k].weight < minGraphWeight && !isPath) continue;

        float x1 = scrX[u], y1 = scrY[u];
        float x2 = scrX[v], y2 = scrY[v];
        MyString wLbl = fmtDouble(allEdges[k].weight, 1);
        float ew = measureTextWidth(wLbl, 9, true) + 8.0f;
        float eh = 15.0f;

        bool placed = false;
        ClickRect chosenBox;
        for (int ti = 0; ti < 5; ++ti) {
            float tFrac = kLabelT[ti];
            float mxMid = x1 + (x2 - x1) * tFrac;
            float myMid = y1 + (y2 - y1) * tFrac;
            ClickRect lBox(mxMid - ew * 0.5f, myMid - eh * 0.5f, ew, eh);

            bool bad = false;
            for (int nIdx = 0; nIdx < nodeCount; ++nIdx) {
                float nrCheck = (nIdx == inspectedIdx) ? (baseNodeR + 6.0f) : (baseNodeR + 3.0f);
                float nearX = clampF(scrX[nIdx], lBox.x, lBox.x + lBox.w);
                float nearY = clampF(scrY[nIdx], lBox.y, lBox.y + lBox.h);
                float ddx = scrX[nIdx] - nearX;
                float ddy = scrY[nIdx] - nearY;
                if (ddx * ddx + ddy * ddy < (nrCheck + 4.0f) * (nrCheck + 4.0f)) {
                    bad = true;
                    break;
                }
            }
            if (bad) continue;

            for (int cIdx = 0; cIdx < clusterLabelRects.size(); ++cIdx) {
                const ClickRect& ob = clusterLabelRects[cIdx];
                if (lBox.x < ob.x + ob.w + 4.0f && lBox.x + lBox.w + 4.0f > ob.x &&
                    lBox.y < ob.y + ob.h + 4.0f && lBox.y + lBox.h + 4.0f > ob.y) {
                    bad = true;
                    break;
                }
            }
            if (bad) continue;

            for (int pIdx = 0; pIdx < placedEdgeLabels.size(); ++pIdx) {
                const ClickRect& ob = placedEdgeLabels[pIdx];
                if (lBox.x < ob.x + ob.w + 4.0f && lBox.x + lBox.w + 4.0f > ob.x &&
                    lBox.y < ob.y + ob.h + 4.0f && lBox.y + lBox.h + 4.0f > ob.y) {
                    bad = true;
                    break;
                }
            }
            if (!bad) {
                chosenBox = lBox;
                placed = true;
                break;
            }
        }
        if (!placed) continue;
        placedEdgeLabels.pushBack(chosenBox);

        drawRoundedRect(chosenBox.x, chosenBox.y, chosenBox.w, chosenBox.h, 5.0f,
                        p.surface, isPath ? p.amber : p.blue, 1.0f);
        drawText(wLbl, chosenBox.x + 4.0f, chosenBox.y + 2.0f, 9, isPath ? p.amber : p.blue, true);
    }

    // Draw All 27 Meeting Nodes
    for (int i = 0; i < nodeCount; ++i) {
        const MeetingNode& mn = graph.getNode(i);
        float nx = scrX[i];
        float ny = scrY[i];
        bool isInsp = (i == inspectedIdx);
        bool inPath = dTrail.contains(i);
        bool isTarget = (dTrail.size() > 1 && dTrail[dTrail.size() - 1] == i);
        bool teamMatch = nodeMatchesTeamFilter(i);

        float nr = isInsp ? (baseNodeR + 3.0f) : baseNodeR;
        ClickRect rawBox(nx - nr, ny - nr, nr * 2.0f, nr * 2.0f);
        ClickRect clippedBox = clipClickRectBox(rawBox, canvasX + 2.0f, contentTop + 2.0f,
                                                canvasX + canvasW - 2.0f, contentTop + contentH - 2.0f);
        graphNodeRects.pushBack(clippedBox);
        graphNodeIds.pushBack(i);

        bool hov = clippedBox.contains(mx, my);
        if (hov) hoveredGraphNodeIdx = i;

        sf::Color nodeCol = p.blue;
        if (mn.stage == 'b') nodeCol = p.coral;
        else if (mn.stage == 'c') nodeCol = p.green;
        else if (mn.stage == 'd') nodeCol = p.amber;

        unsigned char alpha = teamMatch || isInsp || inPath ? 255 : 64;

        if (isInsp || isTarget || hov) {
            float haloR = nr + 4.5f;
            sf::CircleShape halo(haloR);
            halo.setFillColor(sf::Color::Transparent);
            sf::Color hCol = isTarget ? p.amber : (hov ? p.blue : p.coral);
            halo.setOutlineColor(hCol);
            halo.setOutlineThickness(2.0f);
            halo.setPosition({nx - haloR, ny - haloR});
            window.draw(halo);
        }

        if (alpha == 255) {
            sf::CircleShape sh(nr);
            sh.setFillColor(sf::Color(24, 27, 34, 20));
            sh.setPosition({nx - nr, ny - nr + 2.0f});
            window.draw(sh);
        }

        sf::CircleShape circ(nr);
        circ.setFillColor(sf::Color(p.surface.r, p.surface.g, p.surface.b, alpha));
        sf::Color ringCol = inPath ? p.amber : (isInsp ? p.coral : nodeCol);
        ringCol.a = alpha;
        circ.setOutlineColor(ringCol);
        circ.setOutlineThickness(isInsp ? 2.8f : 2.0f);
        circ.setPosition({nx - nr, ny - nr});
        window.draw(circ);

        unsigned int idSz = (totalScale >= 0.90f) ? 9u : 8u;
        float tw = measureTextWidth(mn.meetingId, idSz, true, true);
        sf::Color txtCol = p.text;
        txtCol.a = alpha;
        drawText(mn.meetingId, nx - tw * 0.5f, ny - static_cast<float>(idSz) * 0.62f, idSz, txtCol, true, true);
    }

    // Bottom-left Stage Legend inside canvas
    const char stChars[4] = { 'a', 'b', 'c', 'd' };
    sf::Color stCols[4] = { p.blue, p.coral, p.green, p.amber };
    float lx = canvasX + 14.0f;
    float ly = contentTop + contentH - 32.0f;
    for (int k = 0; k < 4; ++k) {
        MyString lbl = MyString("Stg ") + fmtChar(stChars[k]);
        float pw = measureTextWidth(lbl, 10) + 24.0f;
        drawPill(lbl, lx, ly, 20.0f, p.surface, p.border, stCols[k], 10, 8.0f, true, stCols[k]);
        lx += pw + 6.0f;
    }

    // Pick-Dijkstra-Target Banner if active
    if (pickDijkstraTargetMode) {
        MyString pMsg("Target Selection Active: Left-click any node on canvas to set Dijkstra Target");
        float pw = measureTextWidth(pMsg, 11, false, true) + 24.0f;
        drawElevatedCard(canvasX + 14.0f, contentTop + 12.0f, pw, 28.0f, 14.0f, p.amberBg, p.amber, 1.2f);
        drawText(pMsg, canvasX + 26.0f, contentTop + 18.0f, 11, p.amber, false, true);
    }

    // Hover Tooltip inside canvas bottom-right
    if (hoveredGraphNodeIdx >= 0 && hoveredGraphNodeIdx < nodeCount) {
        const MeetingNode& hn = graph.getNode(hoveredGraphNodeIdx);
        float tipW = minF(290.0f, canvasW - 28.0f);
        float tipH = 56.0f;
        float tipX = canvasX + canvasW - tipW - 14.0f;
        float tipY = contentTop + contentH - tipH - 12.0f;
        drawElevatedCard(tipX, tipY, tipW, tipH, 10.0f, p.surface, p.borderStrong, 1.1f);
        drawText(hn.meetingId + MyString("  |  Team ") + hn.teamId + MyString("  |  Stg ") + fmtChar(hn.stage),
                 tipX + 12.0f, tipY + 8.0f, 11, p.coral, false, true);
        drawText(fmtInt(hn.turnCount) + MyString(" turns  |  ") + fmtInt(hn.adj.size()) + MyString(" top links"),
                 tipX + 12.0f, tipY + 29.0f, 10, p.muted);
    }

    window.setView(prevCanvasView);

    // 5. Right Inspector Sidebar (Scrollable)
    drawElevatedCard(graphSideX, contentTop, graphSideW, contentH, 14.0f, p.surface, p.border, 1.0f);
    graphSideViewTop = contentTop + 6.0f;
    graphSideViewBottom = contentTop + contentH - 6.0f;
    float sideViewH = maxF(100.0f, graphSideViewBottom - graphSideViewTop);

    // Collect deduplicated outgoing + incoming connections for inspectedIdx
    DynamicArray<NeighborConn> conns(16);
    if (inspectedIdx >= 0 && inspectedIdx < nodeCount) {
        for (int k = 0; k < allEdges.size(); ++k) {
            int nb = -1;
            if (allEdges[k].u == inspectedIdx) nb = allEdges[k].v;
            else if (allEdges[k].v == inspectedIdx) nb = allEdges[k].u;
            if (nb < 0) continue;
            if (allEdges[k].weight < minGraphWeight) continue;

            NeighborConn nc;
            nc.neighborIdx = nb;
            nc.weight = allEdges[k].weight;
            nc.topics = allEdges[k].topics;
            conns.pushBack(nc);
        }
        manualHeapSortDesc(conns);
    }

    // Measure sidebar content height first for clean scroll clamping
    float measureY = 8.0f;
    measureY += 118.0f; // Meeting Header + Search Related Query CTA + Set Dijkstra Target button

    MyString dPathStr;
    bool dijkstraHasHiddenHop = false;
    if (dTrail.isEmpty()) {
        dPathStr = MyString("Right-click a node or click Set Dijkstra Target.");
    } else {
        for (int i = 0; i < dTrail.size(); ++i) {
            if (i > 0) {
                dPathStr.append(" -> ");
                int u = dTrail[i - 1], v = dTrail[i];
                int lo = (u < v) ? u : v;
                int hi = (u < v) ? v : u;
                for (int k = 0; k < allEdges.size(); ++k) {
                    if (allEdges[k].u == lo && allEdges[k].v == hi && allEdges[k].weight < minGraphWeight) {
                        dijkstraHasHiddenHop = true;
                        break;
                    }
                }
            }
            dPathStr.append(graph.getNode(dTrail[i]).meetingId);
        }
        dPathStr.append("\nCost: ");
        dPathStr.append(fmtDouble(app.getLastDijkstraDist(), 2));
        if (dijkstraHasHiddenHop && minGraphWeight > 0.0) {
            dPathStr.append("\nNote: Path uses hop(s) below >=");
            dPathStr.append(fmtInt(static_cast<int>(minGraphWeight)));
            dPathStr.append(" filter.");
        }
    }
    MyString wdPath = wrapTextManual(dPathStr, monoFont, 10, graphSideW - 40.0f, false);
    float dpH = 16.0f + static_cast<float>(countLines(wdPath)) * 14.5f;
    measureY += 18.0f + dpH + 14.0f;

    // Connections header + rows
    measureY += 20.0f;
    measureY += conns.isEmpty() ? 26.0f : (static_cast<float>(conns.size()) * 44.0f + 8.0f);

    // BFS Recommendations header + rows
    measureY += 20.0f;
    measureY += recs.isEmpty() ? 26.0f : (static_cast<float>(recs.size()) * 48.0f + 10.0f);

    graphSideContentH = measureY;
    float sideMaxScroll = maxF(0.0f, graphSideContentH - sideViewH);
    graphSideScrollY = clampF(graphSideScrollY, 0.0f, sideMaxScroll);

    sf::View prevSideView = pushClippedViewport(window, winW, winH,
                                                graphSideX + 2.0f, graphSideViewTop,
                                                graphSideW - 4.0f, sideViewH);

    float sy = graphSideViewTop + 8.0f - graphSideScrollY;
    float innerW = graphSideW - 24.0f;
    float sx = graphSideX + 12.0f;

    // A. Selected Meeting Header + Primary CTA
    if (inspectedIdx >= 0 && inspectedIdx < nodeCount) {
        const MeetingNode& mn = graph.getNode(inspectedIdx);
        drawText(mn.meetingId, sx + 2.0f, sy, 18, p.text, true, true);

        float badgeX = sx + measureTextWidth(mn.meetingId, 18, true, true) + 12.0f;
        drawPill(mn.teamId, badgeX, sy + 2.0f, 20.0f, p.blueBg, p.border, p.blue, 10, 8.0f);
        badgeX += measureTextWidth(mn.teamId, 10) + 22.0f;
        MyString stLbl = MyString("Stg ") + fmtChar(mn.stage);
        drawPill(stLbl, badgeX, sy + 2.0f, 20.0f, p.surfaceAlt, p.border, p.text, 10, 7.0f);

        sy += 26.0f;
        drawText(fmtInt(mn.turnCount) + MyString(" transcript turns  |  ")
                 + fmtInt(conns.size()) + MyString(" visible connections"),
                 sx + 2.0f, sy, 10, p.muted);
        sy += 22.0f;

        // Primary CTA: Search Related Query ->
        ClickRect srBtn(sx, sy, innerW, 32.0f);
        bool srHov = srBtn.contains(mx, my) && my >= graphSideViewTop && my <= graphSideViewBottom;
        drawRoundedRect(srBtn.x, srBtn.y, srBtn.w, srBtn.h, 8.0f,
                        srHov ? sf::Color(198, 62, 36) : p.coral,
                        p.coral, 1.0f);
        MyString srLbl("Search Related Query ->");
        float srw = measureTextWidth(srLbl, 12, false, true);
        drawText(srLbl, srBtn.x + (srBtn.w - srw) * 0.5f, srBtn.y + 8.0f, 12, sf::Color::White, false, true);
        graphSearchJumpRect = clipClickRect(srBtn, graphSideViewTop, graphSideViewBottom);
        sy += 38.0f;

        // Secondary CTA: Set Dijkstra Target
        ClickRect dtBtn(sx, sy, innerW, 26.0f);
        bool dtHov = dtBtn.contains(mx, my) && my >= graphSideViewTop && my <= graphSideViewBottom;
        drawRoundedRect(dtBtn.x, dtBtn.y, dtBtn.w, dtBtn.h, 8.0f,
                        pickDijkstraTargetMode ? p.amberBg : (dtHov ? p.surfaceAlt : p.bg),
                        pickDijkstraTargetMode ? p.amber : (dtHov ? p.amber : p.border), 1.0f);
        MyString dtLbl = pickDijkstraTargetMode
            ? MyString("Click a Canvas Node as Target (Cancel)")
            : MyString("Set Dijkstra Target");
        float dtw = measureTextWidth(dtLbl, 10, false, true);
        drawText(dtLbl, dtBtn.x + (dtBtn.w - dtw) * 0.5f, dtBtn.y + 6.0f, 10,
                 pickDijkstraTargetMode ? p.amber : p.text, false, true);
        graphSetTargetBtnRect = clipClickRect(dtBtn, graphSideViewTop, graphSideViewBottom);
        sy += 34.0f;
    }

    // B. Dijkstra Shortest Path Card
    drawText(MyString("DIJKSTRA SHORTEST PATH (MINHEAP)"), sx + 2.0f, sy, 10, p.amber, false, true);
    sy += 18.0f;
    drawRoundedRect(sx, sy, innerW, dpH, 8.0f, p.amberBg, p.border, 1.0f);
    drawText(wdPath, sx + 8.0f, sy + 7.0f, 10, p.amber, true);
    sy += dpH + 14.0f;

    // C. Connections List (Outgoing + Incoming, Deduplicated, Filtered by minGraphWeight)
    MyString connHdr = MyString("CONNECTIONS (") + fmtInt(conns.size()) + MyString(")");
    drawText(connHdr, sx + 2.0f, sy, 10, p.text, false, true);
    sy += 18.0f;

    if (conns.isEmpty()) {
        drawText(MyString("No connections >= current weight threshold."), sx + 2.0f, sy, 10, p.muted);
        sy += 24.0f;
    } else {
        for (int i = 0; i < conns.size(); ++i) {
            const NeighborConn& nc = conns[i];
            const MeetingNode& nbNode = graph.getNode(nc.neighborIdx);
            ClickRect cr(sx, sy, innerW, 38.0f);
            bool hov = cr.contains(mx, my) && my >= graphSideViewTop && my <= graphSideViewBottom;
            drawRoundedRect(cr.x, cr.y, cr.w, cr.h, 8.0f,
                            hov ? p.blueBg : p.bg,
                            hov ? p.blue : p.border, 1.0f);

            MyString cTitle = nbNode.meetingId + MyString("  (") + nbNode.teamId + MyString(")");
            drawText(cTitle, cr.x + 10.0f, cr.y + 5.0f, 11, hov ? p.blue : p.text, false, true);

            MyString wStr = MyString("w=") + fmtDouble(nc.weight, 1);
            float ww = measureTextWidth(wStr, 10, true);
            drawText(wStr, cr.x + cr.w - ww - 10.0f, cr.y + 5.0f, 10, p.blue, true);

            MyString topLine = nc.topics.isEmpty() ? MyString("semantic topic overlap") : truncateWithEllipsis(nc.topics, 40);
            drawText(topLine, cr.x + 10.0f, cr.y + 21.0f, 10, p.muted);

            ClickRect clippedCr = clipClickRect(cr, graphSideViewTop, graphSideViewBottom);
            if (clippedCr.h > 0.0f) {
                graphConnRects.pushBack(clippedCr);
                graphConnIds.pushBack(nc.neighborIdx);
            }
            sy += 44.0f;
        }
    }

    sy += 4.0f;

    // D. 1-Hop / 2-Hop BFS Recommendations (Queue)
    drawText(MyString("1-HOP / 2-HOP BFS RECOMMENDATIONS (QUEUE)"), sx + 2.0f, sy, 10, p.blue, false, true);
    sy += 18.0f;

    if (recs.isEmpty()) {
        drawText(MyString("No BFS recommendations available."), sx + 2.0f, sy, 10, p.muted);
        sy += 24.0f;
    } else {
        for (int i = 0; i < recs.size(); ++i) {
            const GraphRec& gr = recs[i];
            ClickRect rr(sx, sy, innerW, 42.0f);
            bool hov = rr.contains(mx, my) && my >= graphSideViewTop && my <= graphSideViewBottom;
            drawRoundedRect(rr.x, rr.y, rr.w, rr.h, 8.0f,
                            hov ? p.coralBg : p.bg,
                            hov ? p.coral : p.border, 1.0f);

            MyString rTitle = MyString("#") + fmtInt(i + 1) + MyString(" ") + gr.meetingId
                + MyString("  (") + fmtInt(gr.hops) + MyString("-hop  w=") + fmtDouble(gr.score, 1) + MyString(")");
            drawText(rTitle, rr.x + 10.0f, rr.y + 5.0f, 11, hov ? p.coral : p.text, false, true);
            MyString cleanedVia = cleanTopicLabel(gr.viaTopics);
            drawText(cleanedVia.isEmpty() ? MyString("same-team continuity") : truncateWithEllipsis(cleanedVia, 40),
                     rr.x + 10.0f, rr.y + 23.0f, 10, p.muted);

            ClickRect clippedRr = clipClickRect(rr, graphSideViewTop, graphSideViewBottom);
            if (clippedRr.h > 0.0f) {
                graphRecRects.pushBack(clippedRr);
                graphRecIds.pushBack(gr.meetingIdx);
            }
            sy += 48.0f;
        }
    }

    window.setView(prevSideView);

    if (graphSideContentH > sideViewH + 4.0f) {
        float barX = graphSideX + graphSideW - 7.0f;
        float ratio = sideViewH / graphSideContentH;
        float thumbH = maxF(28.0f, sideViewH * ratio);
        float frac = (sideMaxScroll > 0.0f) ? (graphSideScrollY / sideMaxScroll) : 0.0f;
        float thumbY = graphSideViewTop + frac * (sideViewH - thumbH);
        drawRoundedRect(barX, graphSideViewTop, 4.0f, sideViewH, 2.0f, p.surfaceAlt, sf::Color::Transparent, 0.0f);
        drawRoundedRect(barX, thumbY, 4.0f, thumbH, 2.0f, p.borderStrong, sf::Color::Transparent, 0.0f);
    }
}

void GUIManager::drawPopovers(const ThemePalette& p, float mx, float my) {
    teamOptionRects.clear();
    suggestionRects.clear();
    starterPopChipRects.clear();
    if (activeView != 0) return;

    // 1. Upward-opening Team Scope Popover
    if (teamMenuOpen) {
        int cols = 3;
        int rows = (teamOptions.size() + cols - 1) / cols;
        float btnW = 92.0f, btnH = 26.0f, gap = 6.0f;
        float popW = static_cast<float>(cols) * btnW + static_cast<float>(cols - 1) * gap + 24.0f;
        float popH = 34.0f + static_cast<float>(rows) * (btnH + gap) + 6.0f;
        float popX = clampF(teamDropRect.x, 16.0f, static_cast<float>(winW) - popW - 16.0f);
        float popY = maxF(64.0f, teamDropRect.y - popH - 8.0f);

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

    // 2. Upward-opening Starter Queries Popover
    if (startersMenuOpen && !teamMenuOpen) {
        const DynamicArray<PresetQuery>& starters = app.getStarterQueries();
        float itemH = 38.0f;
        float gap = 5.0f;
        float popW = minF(540.0f, static_cast<float>(winW) - 32.0f);
        float popH = 32.0f + static_cast<float>(starters.size()) * (itemH + gap) + 6.0f;
        float popX = clampF(startersToggleRect.x + startersToggleRect.w - popW, 16.0f, static_cast<float>(winW) - popW - 16.0f);
        float popY = maxF(64.0f, startersToggleRect.y - popH - 8.0f);

        drawElevatedCard(popX, popY, popW, popH, 12.0f, p.surface, p.borderStrong, 1.2f);
        drawText(MyString("STARTER QUERIES (8 VERIFIED AMI CORPUS QUESTIONS)"), popX + 14.0f, popY + 9.0f, 10, p.blue, false, true);

        for (int i = 0; i < starters.size(); ++i) {
            float sy = popY + 28.0f + static_cast<float>(i) * (itemH + gap);
            ClickRect sr(popX + 10.0f, sy, popW - 20.0f, itemH);
            starterPopChipRects.pushBack(sr);
            bool hov = sr.contains(mx, my);
            drawRoundedRect(sr.x, sr.y, sr.w, sr.h, 8.0f,
                            hov ? p.coralBg : p.bg,
                            hov ? p.coral : p.border, 1.0f);

            MyString scopeTag = starters[i].teamFilter.equalsIgnoreCase("AUTO") ? MyString("ALL") : starters[i].teamFilter;
            drawPill(scopeTag, sr.x + 8.0f, sr.y + 9.0f, 18.0f, p.blueBg, p.border, p.blue, 9, 6.0f);
            float sw = measureTextWidth(scopeTag, 9) + 16.0f;
            drawText(truncateWithEllipsis(starters[i].label, 48), sr.x + 12.0f + sw, sr.y + 4.0f, 11,
                     hov ? p.coral : p.text, false, true);
            drawText(truncateWithEllipsis(starters[i].query, 68), sr.x + 12.0f + sw, sr.y + 20.0f, 9, p.muted);
        }
    }

    // 3. Upward-opening Trie Autocomplete Popup
    if (searchFocused && !suggestions.isEmpty() && !teamMenuOpen && !startersMenuOpen) {
        float itemH = 26.0f;
        float popH = 28.0f + static_cast<float>(suggestions.size()) * itemH + 6.0f;
        float popW = minF(320.0f, maxF(200.0f, inputRect.w));
        float popX = clampF(inputRect.x, 16.0f, static_cast<float>(winW) - popW - 16.0f);
        float popY = maxF(64.0f, inputRect.y - popH - 8.0f);

        drawElevatedCard(popX, popY, popW, popH, 10.0f, p.surface, p.borderStrong, 1.2f);
        drawText(MyString("TRIE [Tab]: ") + autocompleteToken, popX + 12.0f, popY + 7.0f, 10, p.muted, false, true);

        for (int i = 0; i < suggestions.size(); ++i) {
            ClickRect sr(popX + 6.0f, popY + 26.0f + static_cast<float>(i) * itemH, popW - 12.0f, itemH - 2.0f);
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
    // Handle Upward Popovers First
    if (activeView == 0 && teamMenuOpen) {
        for (int i = 0; i < teamOptionRects.size(); ++i) {
            if (teamOptionRects[i].contains(mx, my)) {
                selectedTeamMode = teamOptions[i];
                teamMenuOpen = false;
                if (!app.getCurrentQuery().isEmpty()) {
                    app.setTeamFilter(selectedTeamMode);
                    scrollToLatestPending = true;
                }
                return;
            }
        }
        if (!teamDropRect.contains(mx, my)) teamMenuOpen = false;
    }

    if (activeView == 0 && startersMenuOpen) {
        const DynamicArray<PresetQuery>& starters = app.getStarterQueries();
        for (int i = 0; i < starterPopChipRects.size() && i < starters.size(); ++i) {
            if (starterPopChipRects[i].contains(mx, my)) {
                triggerSearch(starters[i].query, starters[i].teamFilter);
                return;
            }
        }
        if (!startersToggleRect.contains(mx, my)) {
            startersMenuOpen = false;
        }
    }

    if (activeView == 0 && !suggestionRects.isEmpty()) {
        for (int i = 0; i < suggestionRects.size(); ++i) {
            if (suggestionRects[i].contains(mx, my)) {
                applySuggestion(i);
                return;
            }
        }
    }

    // Top Navbar
    if (logoRect.contains(mx, my)) {
        activeView = 0;
        teamMenuOpen = false;
        startersMenuOpen = false;
        return;
    }
    for (int i = 0; i < 2; ++i) {
        if (tabRects[i].contains(mx, my)) {
            activeView = i;
            teamMenuOpen = false;
            startersMenuOpen = false;
            suggestions.clear();
            return;
        }
    }

    if (activeView == 0) {
        // Composer Bar
        if (teamDropRect.contains(mx, my)) {
            teamMenuOpen = !teamMenuOpen;
            startersMenuOpen = false;
            return;
        }
        if (startersToggleRect.contains(mx, my)) {
            startersMenuOpen = !startersMenuOpen;
            teamMenuOpen = false;
            return;
        }
        if (searchBtnRect.contains(mx, my)) {
            triggerSearch(inputBuffer, selectedTeamMode);
            return;
        }
        if (clearChatBtnRect.contains(mx, my)) {
            inputBuffer.clear();
            suggestions.clear();
            hoveredSuggestion = -1;
            teamMenuOpen = false;
            startersMenuOpen = false;
            conversationScrollY = 0.0f;
            scrollToLatestPending = false;
            if (!app.getConversation().isEmpty()) {
                app.clearConversation();
                toastMessage = "Conversation cleared.";
                toastTimer = 1.6f;
            }
            searchFocused = true;
            caretTimer = 0.0f;
            return;
        }
        if (backBtnRect.contains(mx, my)) {
            if (app.goBack()) {
                inputBuffer = app.getCurrentQuery();
                selectedTeamMode = app.getActiveTeamFilter();
                scrollToLatestPending = true;
            }
            return;
        }
        if (!inputBuffer.isEmpty() && inputClearIconRect.contains(mx, my)) {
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

        // Empty State Starter Query Chips
        const DynamicArray<PresetQuery>& starters = app.getStarterQueries();
        for (int i = 0; i < presetChipRects.size() && i < starters.size(); ++i) {
            if (presetChipRects[i].contains(mx, my)) {
                triggerSearch(starters[i].query, starters[i].teamFilter);
                return;
            }
        }

        // Conversation Feed Actions (Traces, Evidence Chunks, Answer Buttons)
        for (int i = 0; i < traceToggleRects.size(); ++i) {
            if (traceToggleRects[i].rect.contains(mx, my)) {
                app.toggleTraceExpanded(traceToggleRects[i].convIdx);
                return;
            }
        }
        for (int i = 0; i < traceEvidenceRects.size(); ++i) {
            if (traceEvidenceRects[i].rect.contains(mx, my)) {
                app.selectConversationHit(traceEvidenceRects[i].convIdx, traceEvidenceRects[i].hitIdx);
                return;
            }
        }
        for (int i = 0; i < traceSpeakCtxRects.size(); ++i) {
            if (traceSpeakCtxRects[i].rect.contains(mx, my)) {
                int cIdx = traceSpeakCtxRects[i].convIdx;
                int hIdx = traceSpeakCtxRects[i].hitIdx;
                if (hIdx >= 0) app.selectConversationHit(cIdx, hIdx);
                app.speakSelectedContext();
                return;
            }
        }
        for (int i = 0; i < traceStopCtxRects.size(); ++i) {
            if (traceStopCtxRects[i].rect.contains(mx, my)) {
                app.stopSpeaking();
                return;
            }
        }
        for (int i = 0; i < traceInspectGraphRects.size(); ++i) {
            if (traceInspectGraphRects[i].rect.contains(mx, my)) {
                const DynamicArray<ConversationTurn>& conv = app.getConversation();
                int cIdx = traceInspectGraphRects[i].convIdx;
                if (cIdx >= 0 && cIdx < conv.size()) jumpToGraphForTurn(conv[cIdx]);
                return;
            }
        }
        for (int i = 0; i < answerListenRects.size(); ++i) {
            if (answerListenRects[i].rect.contains(mx, my)) {
                const DynamicArray<ConversationTurn>& conv = app.getConversation();
                int cIdx = answerListenRects[i].convIdx;
                if (cIdx >= 0 && cIdx < conv.size()) {
                    app.speakText(GroundedSynthesizer::formatForSpeech(conv[cIdx].answer));
                }
                return;
            }
        }
        for (int i = 0; i < answerStopRects.size(); ++i) {
            if (answerStopRects[i].rect.contains(mx, my)) {
                app.stopSpeaking();
                return;
            }
        }
        for (int i = 0; i < answerInspectGraphRects.size(); ++i) {
            if (answerInspectGraphRects[i].rect.contains(mx, my)) {
                const DynamicArray<ConversationTurn>& conv = app.getConversation();
                int cIdx = answerInspectGraphRects[i].convIdx;
                if (cIdx >= 0 && cIdx < conv.size()) jumpToGraphForTurn(conv[cIdx]);
                return;
            }
        }
    } else {
        // Tab 2: Graph Toolbar
        for (int i = 0; i < graphFilterTeamRects.size() && i < graphFilterTeamLabels.size(); ++i) {
            if (graphFilterTeamRects[i].contains(mx, my)) {
                selectedGraphTeam = graphFilterTeamLabels[i];
                if (!selectedGraphTeam.equalsIgnoreCase("ALL")) {
                    const WeightedGraph& graph = app.getGraph();
                    TurnNode* sel = app.getSelectedTurn();
                    int curIdx = (sel && sel->meetingIdx >= 0 && sel->meetingIdx < graph.getNodeCount())
                        ? sel->meetingIdx : 0;
                    if (!graph.getNode(curIdx).teamId.equalsIgnoreCase(selectedGraphTeam)) {
                        for (int n = 0; n < graph.getNodeCount(); ++n) {
                            if (graph.getNode(n).teamId.equalsIgnoreCase(selectedGraphTeam)) {
                                app.jumpToMeeting(n);
                                break;
                            }
                        }
                    }
                }
                return;
            }
        }

        for (int i = 0; i < 4; ++i) {
            if (graphWeightRects[i].contains(mx, my)) {
                minGraphWeight = graphWeightValues[i];
                return;
            }
        }

        if (graphZoomOutRect.contains(mx, my)) {
            graphZoom = clampF(graphZoom * 0.85f, 0.55f, 2.60f);
            return;
        }
        if (graphZoomInRect.contains(mx, my)) {
            graphZoom = clampF(graphZoom * 1.18f, 0.55f, 2.60f);
            return;
        }
        if (graphZoomResetRect.contains(mx, my)) {
            graphZoom = 1.0f;
            graphPanX = 0.0f;
            graphPanY = 0.0f;
            return;
        }

        // Right Inspector Sidebar Actions
        if (graphSearchJumpRect.contains(mx, my)) {
            TurnNode* sel = app.getSelectedTurn();
            int idx = (sel && sel->meetingIdx >= 0 && sel->meetingIdx < app.getGraph().getNodeCount())
                ? sel->meetingIdx : 0;
            MyString scope;
            MyString relatedQ = app.buildRelatedSearchQuery(idx, scope);
            if (!relatedQ.isEmpty()) {
                triggerSearch(relatedQ, scope);
            }
            return;
        }
        if (graphSetTargetBtnRect.contains(mx, my)) {
            pickDijkstraTargetMode = !pickDijkstraTargetMode;
            return;
        }

        for (int i = 0; i < graphConnRects.size(); ++i) {
            if (graphConnRects[i].contains(mx, my)) {
                int mIdx = graphConnIds[i];
                if (isRightClick || pickDijkstraTargetMode) {
                    app.setCustomGraphTarget(mIdx);
                    pickDijkstraTargetMode = false;
                } else {
                    app.jumpToMeeting(mIdx);
                }
                return;
            }
        }
        for (int i = 0; i < graphRecRects.size(); ++i) {
            if (graphRecRects[i].contains(mx, my)) {
                int mIdx = graphRecIds[i];
                if (isRightClick || pickDijkstraTargetMode) {
                    app.setCustomGraphTarget(mIdx);
                    pickDijkstraTargetMode = false;
                } else {
                    app.jumpToMeeting(mIdx);
                }
                return;
            }
        }

        // Canvas Nodes (Right-click directly or Left-click on release without drag)
        for (int i = 0; i < graphNodeRects.size(); ++i) {
            if (graphNodeRects[i].contains(mx, my)) {
                int mIdx = graphNodeIds[i];
                if (isRightClick || pickDijkstraTargetMode) {
                    app.setCustomGraphTarget(mIdx);
                    pickDijkstraTargetMode = false;
                } else {
                    app.jumpToMeeting(mIdx);
                }
                return;
            }
        }
    }
}

void GUIManager::handleMouseScroll(float mx, float my, float delta) {
    if (activeView == 0) {
        if (my < convViewTop || my > convViewBottom) return;
        float viewH = maxF(120.0f, convViewBottom - convViewTop);
        float step = -delta * 42.0f;
        conversationScrollY = clampF(conversationScrollY + step, 0.0f, maxF(0.0f, conversationContentH - viewH));
        return;
    }

    // ActiveView == 1 (Graph Tab)
    if (graphCanvasRect.contains(mx, my)) {
        float canvasW = graphCanvasRect.w;
        float contentH = graphCanvasRect.h;
        float baseScale = clampF(minF((canvasW - 56.0f) / 860.0f, (contentH - 68.0f) / 520.0f), 0.45f, 1.35f);
        float oldTotalScale = baseScale * graphZoom;
        float canvasMidX = graphCanvasRect.x + canvasW * 0.5f;
        float canvasMidY = graphCanvasRect.y + contentH * 0.5f;

        float worldX = (mx - canvasMidX - graphPanX) / oldTotalScale;
        float worldY = (my - canvasMidY - graphPanY) / oldTotalScale;

        float factor = (delta > 0.0f) ? 1.12f : 0.89f;
        graphZoom = clampF(graphZoom * factor, 0.55f, 2.60f);

        float newTotalScale = baseScale * graphZoom;
        graphPanX = mx - canvasMidX - worldX * newTotalScale;
        graphPanY = my - canvasMidY - worldY * newTotalScale;
        return;
    }

    if (mx >= graphSideX && mx <= graphSideX + graphSideW &&
        my >= graphSideViewTop && my <= graphSideViewBottom) {
        float sideViewH = maxF(100.0f, graphSideViewBottom - graphSideViewTop);
        float step = -delta * 38.0f;
        graphSideScrollY = clampF(graphSideScrollY + step, 0.0f, maxF(0.0f, graphSideContentH - sideViewH));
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
            if (activeView != 0) continue;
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
                startersMenuOpen = false;
                inputBuffer.pushBack(static_cast<char>(uc));
                app.getAutocomplete(inputBuffer, suggestions, autocompleteToken);
                hoveredSuggestion = -1;
            }
            continue;
        }
        if (const auto* keyEvt = event->getIf<sf::Event::KeyPressed>()) {
            caretTimer = 0.0f;
            if (keyEvt->code == sf::Keyboard::Key::F12) {
                MyString outPath = (activeView == 0) ? MyString("docs/gui_search.png") : MyString("docs/gui_graph.png");
                if (captureScreenshot(outPath)) {
                    toastMessage = MyString("Saved ") + outPath;
                    toastTimer = 2.5f;
                }
                continue;
            }
            if (activeView != 0) {
                if (keyEvt->code == sf::Keyboard::Key::Escape) {
                    pickDijkstraTargetMode = false;
                }
                continue;
            }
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
                    triggerSearch(inputBuffer, selectedTeamMode);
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
                startersMenuOpen = false;
                hoveredSuggestion = -1;
            }
            continue;
        }
        if (const auto* mouseEvt = event->getIf<sf::Event::MouseButtonPressed>()) {
            sf::Vector2f pos = window.mapPixelToCoords(mouseEvt->position);
            if (activeView == 1 && mouseEvt->button == sf::Mouse::Button::Left &&
                graphCanvasRect.contains(pos.x, pos.y)) {
                isPanningGraph = true;
                panDragged = false;
                panStartMouseX = pos.x;
                panStartMouseY = pos.y;
                panLastMouseX = pos.x;
                panLastMouseY = pos.y;
            } else if (mouseEvt->button == sf::Mouse::Button::Left ||
                       mouseEvt->button == sf::Mouse::Button::Right) {
                handleMouseClick(pos.x, pos.y, mouseEvt->button == sf::Mouse::Button::Right);
            }
            continue;
        }
        if (const auto* moveEvt = event->getIf<sf::Event::MouseMoved>()) {
            if (activeView == 1 && isPanningGraph) {
                sf::Vector2f pos = window.mapPixelToCoords(moveEvt->position);
                float totalDx = pos.x - panStartMouseX;
                float totalDy = pos.y - panStartMouseY;
                if (!panDragged && (totalDx * totalDx + totalDy * totalDy) >= 25.0f) {
                    panDragged = true;
                }
                if (panDragged) {
                    graphPanX += pos.x - panLastMouseX;
                    graphPanY += pos.y - panLastMouseY;
                }
                panLastMouseX = pos.x;
                panLastMouseY = pos.y;
            }
            continue;
        }
        if (const auto* relEvt = event->getIf<sf::Event::MouseButtonReleased>()) {
            if (relEvt->button == sf::Mouse::Button::Left && isPanningGraph) {
                sf::Vector2f pos = window.mapPixelToCoords(relEvt->position);
                bool wasDrag = panDragged;
                isPanningGraph = false;
                panDragged = false;
                if (!wasDrag) {
                    handleMouseClick(pos.x, pos.y, false);
                }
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
    startersMenuOpen = false;
    suggestions.clear();
    isPanningGraph = false;
    panDragged = false;
    pickDijkstraTargetMode = false;
    if (activeView == 0) {
        scrollToLatestPending = true;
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

        app.update();
        handleEvents();
        renderFrame();
    }
}
