#include <iostream>
#include "AppController.h"
#include "GUIManager.h"

// ============================================================================
// main.cpp — CS-216 Project #2 Entry Point ("Clean Textbook Edition")
// ----------------------------------------------------------------------------
// 1. Initializes AppController: parses stopwords, roles, presets, and the
//    denoised 27-transcript / 7-team AMI corpus into Zero-STL C++ structures.
// 2. Launches the 2-Tab DPI-aware SFML 3.0.2 GUI (Search + Graph), or runs
//    --screenshot to capture docs/gui_search.png and docs/gui_graph.png.
// ============================================================================

int main(int argc, char* argv[]) {
    bool screenshotMode = false;
    for (int i = 1; i < argc; ++i) {
        if (myStrCmp(argv[i], "--screenshot") == 0) {
            screenshotMode = true;
        }
    }

    std::cout << "[CS-216 Project #2] Loading denoised AMI transcripts into Zero-STL C++ structures...\n";
    AppController controller;
    if (!controller.initialize(MyString("data"))) {
        std::cerr << "[Error] Failed to ingest corpus from data/manifest.txt\n";
        return 1;
    }

    const CorpusStats& st = controller.getStats();
    std::cout << "[Ready] Loaded " << st.totalMeetings << " meetings ("
              << controller.getTeams().size() << " teams), "
              << st.totalTurns << " turns, " << st.uniqueVocab << " unique terms in "
              << st.parseTimeMs << " ms (+ Graph " << st.graphBuildMs << " ms)\n";
    std::cout << "[LLM] Gemini " << (controller.isGeminiEnabled() ? "ENABLED (" : "OFFLINE (")
              << controller.getGeminiModelName().c_str() << ")\n";

    GUIManager gui(controller);
    if (!gui.initWindow(screenshotMode)) {
        std::cerr << "[Error] Failed to initialize SFML 3.0.2 window or system fonts.\n";
        return 1;
    }

    if (screenshotMode) {
        MyString rep;
        controller.runAndSaveBenchmarks(MyString("data/benchmark_log.txt"), rep);

        // 1. Execute preset #0 synchronously and capture Tab 1 (Search + Context + Synthesis)
        const DynamicArray<PresetQuery>& presets = controller.getPresets();
        MyString q = presets.size() > 0
            ? presets[0].query
            : MyString("Team TS3006 planned both an LCD screen and speech recognition. When costs forced a cut, which did they drop, which did they keep, and why?");
        MyString tf = presets.size() > 0 ? presets[0].teamFilter : MyString("AUTO");
        controller.executeSearch(q, tf, true, false);

        gui.setActiveTab(0);
        if (!gui.captureScreenshot(MyString("docs/gui_search.png"))) {
            std::cerr << "[Error] Failed to save docs/gui_search.png\n";
            return 1;
        }

        // 2. Capture Tab 2 (Graph Explorer with 2-ring BFS & Dijkstra shortest path)
        gui.setActiveTab(1);
        if (!gui.captureScreenshot(MyString("docs/gui_graph.png"))) {
            std::cerr << "[Error] Failed to save docs/gui_graph.png\n";
            return 1;
        }

        std::cout << "[Screenshot] Saved docs/gui_search.png and docs/gui_graph.png ("
                  << controller.getSummaryStatus().c_str() << ")\n";
        return 0;
    }

    gui.run();
    return 0;
}
