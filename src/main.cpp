#include <iostream>
#include "AppController.h"
#include "GUIManager.h"

// ============================================================================
// main.cpp — CS-216 Semester Project #2 Entry Point
// ----------------------------------------------------------------------------
// 1. Initializes AppController: parses stopwords, roles, presets, and all 138
//    AMI meeting transcripts (~48,148 turns) into manual C++ data structures.
// 2. Launches the DPI-aware SFML 3.0.2 GUI on the Search Hero view (or runs
//    headless --screenshot capture across all 5 studio modes for verification).
// ============================================================================

int main(int argc, char* argv[]) {
    bool screenshotMode = false;
    for (int i = 1; i < argc; ++i) {
        if (myStrCmp(argv[i], "--screenshot") == 0) {
            screenshotMode = true;
        }
    }

    std::cout << "[CS-216 Project #2] Loading 138 AMI transcripts into Zero-STL C++ structures...\n";
    AppController controller;
    if (!controller.initialize(MyString("data"))) {
        std::cerr << "[Error] Failed to ingest corpus from data/manifest.txt\n";
        return 1;
    }

    const CorpusStats& st = controller.getStats();
    std::cout << "[Ready] Loaded " << st.totalMeetings << " meetings, "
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

        // 1. Capture Hero Bento Dark View
        gui.setCaptureState(0, true, true, false, 0);
        gui.captureScreenshot(MyString("docs/gui_bento_hero.png"));

        // 2. Run real TS3006 query WITH live synthesis (sync) & capture Trace + Raw Hits + Full Transcript Drawer
        const DynamicArray<PresetQuery>& presets = controller.getPresets();
        MyString q = presets.size() > 0
            ? presets[0].query
            : MyString("Team TS3006 planned both an LCD screen and speech recognition. Which did they drop and why?");
        MyString tf = presets.size() > 0 ? presets[0].teamFilter : MyString("AUTO");
        controller.executeSearch(q, tf, true, false);

        gui.setCaptureState(0, false, true, true, 0);
        gui.captureScreenshot(MyString("docs/gui_screenshot.png"));

        // 3. Capture Pre-Meeting Briefing Mode on IS1005 (final stage IS1005c blocked)
        controller.generateTeamPreBrief(MyString("IS1005"), false);
        gui.setCaptureState(1, false, true, false, 0);
        gui.captureScreenshot(MyString("docs/gui_brief_mode.png"));

        // 4. Capture Spacious WeightedGraph Explorer in Warm Ivory Light Theme
        gui.setCaptureState(2, false, false, false, 0);
        gui.captureScreenshot(MyString("docs/gui_light_graph.png"));

        // 5. Capture Data-Structure-Backed History Panel in Dark Theme
        gui.setCaptureState(3, false, true, false, 0);
        gui.captureScreenshot(MyString("docs/gui_history_mode.png"));

        std::cout << "[Screenshot] Saved 5 crisp views using "
                  << controller.getSummaryStatus().c_str() << "\n";
        return 0;
    }

    gui.run();
    return 0;
}
