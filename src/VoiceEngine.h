#ifndef VOICE_ENGINE_H
#define VOICE_ENGINE_H

#include "../modules/MyString.h"
#include "../modules/Queue.h"
#include "../modules/DynamicArray.h"
#include "../modules/DoublyLinkedList.h"

// ============================================================================
// VoiceEngine.h — Windows SAPI Text-to-Speech + Manual FIFO Queue
// Queues [t-1 -> t -> t+1] dialogue turns from DoublyLinkedList into Queue
// and speaks them asynchronously without freezing the SFML GUI.
// ============================================================================

class VoiceEngine {
private:
    void* spVoicePtr; // Opaque ISpVoice* to keep <sapi.h> isolated to .cpp
    bool comInitialized;
    bool available;
    bool speakingNow;
    Queue<MyString> speechQueue;
    MyString currentUtterance;

    void speakNextFromQueue();

public:
    VoiceEngine();
    ~VoiceEngine();

    VoiceEngine(const VoiceEngine&) = delete;
    VoiceEngine& operator=(const VoiceEngine&) = delete;

    bool init();
    void shutdown();

    void enqueueContextWindow(const DynamicArray<TurnNode*>& contextTurns);
    void speakSingleText(const MyString& text);
    void stop();
    void update();

    bool isAvailable() const { return available; }
    bool isSpeaking() const { return speakingNow || !speechQueue.isEmpty(); }
    int queuedCount() const { return speechQueue.size(); }
    const MyString& getCurrentUtterance() const { return currentUtterance; }
};

#endif // VOICE_ENGINE_H
