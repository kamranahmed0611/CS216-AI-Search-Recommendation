#ifndef VOICE_ENGINE_H
#define VOICE_ENGINE_H

#include "../modules/MyString.h"
#include "../modules/Queue.h"

// Asynchronous Windows SAPI 5 Text-to-Speech engine backed by custom Queue<MyString>.
// Keeps <sapi.h> isolated inside VoiceEngine.cpp via an opaque void* handle.
class VoiceEngine {
private:
    void* spVoicePtr;
    Queue<MyString> speechQueue;
    bool comOwned;
    bool available;
    bool speaking;

public:
    VoiceEngine();
    ~VoiceEngine();
    VoiceEngine(const VoiceEngine&) = delete;
    VoiceEngine& operator=(const VoiceEngine&) = delete;

    bool init();
    void shutdown();
    void speakText(const MyString& text);
    void stop();
    void update();

    bool isAvailable() const { return available; }
    bool isSpeaking() const { return speaking; }
};

#endif // VOICE_ENGINE_H
