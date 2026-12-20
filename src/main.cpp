// main.cpp - Program entry point for our CS-216 Search & Recommendation Engine.
// Initializes AppController from data/, then launches SFML GUI (or --screenshot mode).

#include <iostream>
#include "AppController.h"
#include "GUIManager.h"

int main(int argc, char* argv[]) {
    bool screenshotMode = false;
    for (int i = 1; i < argc; ++i) {
        if (myStrCmp(argv[i], "--screenshot") == 0) screenshotMode = true;
    }

    std::cout << "[CS-216] Indexing knowledge base from data/docs/...\n";
    AppController controller;
    if (!controller.initialize(MyString("data"))) {
        std::cerr << "[Error] Failed to ingest documents from data/docs/\n";
        return 1;
    }

    const CorpusStats& st = controller.getStats();
    std::cout << "[Ready] " << st.totalDocs << " docs ("
              << controller.getCategories().size() << " categories), "
              << st.totalSentences << " sentences, " << st.uniqueVocab
              << " vocab, AVL height " << st.avlHeight << " ("
              << st.avlRotations << " rotations), " << st.graphEdges
              << " graph edges in " << st.parseTimeMs << " ms (+ Graph "
              << st.graphBuildMs << " ms)\n";

    GUIManager gui(controller);
    if (!gui.initWindow(screenshotMode)) {
        std::cerr << "[Error] Failed to initialize SFML 3.0.2 window or fonts.\n";
        return 1;
    }

    if (screenshotMode) {
        gui.setActiveTab(0);
        if (!gui.captureScreenshot(MyString("docs/gui_hero.png"))) {
            std::cerr << "[Error] Failed to save docs/gui_hero.png\n";
            return 1;
        }

        const DynamicArray<PresetQuery>& presets = controller.getPresets();
        MyString q = presets.size() > 0
            ? presets[0].query
            : MyString("How does Retrieval-Augmented Generation combine BM25 and neural models?");
        MyString cat = presets.size() > 0 ? presets[0].categoryFilter : MyString("All");
        controller.executeSearch(q, cat, true);

        gui.setActiveTab(0);
        if (!gui.captureScreenshot(MyString("docs/gui_search.png"))) {
            std::cerr << "[Error] Failed to save docs/gui_search.png\n";
            return 1;
        }

        gui.setActiveTab(1);
        if (!gui.captureScreenshot(MyString("docs/gui_graph.png"))) {
            std::cerr << "[Error] Failed to save docs/gui_graph.png\n";
            return 1;
        }

        std::cout << "[Screenshot] Saved docs/gui_hero.png, docs/gui_search.png, docs/gui_graph.png\n";
        return 0;
    }

    gui.run();
    return 0;
}
