#include "VoiceEngine.h"
#include "SystemUtils.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <sapi.h>

// ============================================================================
// VoiceEngine.cpp — Non-Blocking Windows SAPI Speech Queue Driver
// ----------------------------------------------------------------------------
// Owns COM apartment initialization (ISpVoice) and drains a manual FIFO Queue
// of utterances asynchronously inside VoiceEngine::update() per frame.
// ============================================================================

VoiceEngine::VoiceEngine()
    : spVoicePtr(nullptr),
      comInitialized(false),
      available(false),
      speakingNow(false),
      currentUtterance("") {}

VoiceEngine::~VoiceEngine() {
    shutdown();
}

bool VoiceEngine::init() {
    if (available) return true;

    if (!comInitialized) {
        HRESULT hrCom = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        if (SUCCEEDED(hrCom)) {
            comInitialized = true;
        } else if (hrCom == RPC_E_CHANGED_MODE) {
            comInitialized = false;
        }
    }

    ISpVoice* voice = nullptr;
    HRESULT hr = CoCreateInstance(
        CLSID_SpVoice, nullptr, CLSCTX_ALL,
        IID_ISpVoice, reinterpret_cast<void**>(&voice)
    );
    if (SUCCEEDED(hr) && voice != nullptr) {
        spVoicePtr = voice;
        voice->SetRate(1);
        available = true;
        return true;
    }

    spVoicePtr = nullptr;
    available = false;
    return false;
}

void VoiceEngine::shutdown() {
    stop();
    if (spVoicePtr != nullptr) {
        ISpVoice* voice = reinterpret_cast<ISpVoice*>(spVoicePtr);
        voice->Release();
        spVoicePtr = nullptr;
    }
    if (comInitialized) {
        CoUninitialize();
        comInitialized = false;
    }
    available = false;
}

void VoiceEngine::speakNextFromQueue() {
    if (!available || !spVoicePtr) return;
    MyString nextLine;
    if (!speechQueue.dequeue(nextLine)) {
        speakingNow = false;
        currentUtterance.clear();
        return;
    }
    currentUtterance = nextLine;
    wchar_t* wText = SysUtil::toWideAlloc(nextLine);
    ISpVoice* voice = reinterpret_cast<ISpVoice*>(spVoicePtr);
    HRESULT hr = voice->Speak(wText, SPF_ASYNC, nullptr);
    delete[] wText;
    speakingNow = SUCCEEDED(hr);
}

void VoiceEngine::enqueueContextWindow(const DynamicArray<TurnNode*>& contextTurns) {
    if (!available && !init()) return;
    stop();

    for (int i = 0; i < contextTurns.size(); ++i) {
        TurnNode* t = contextTurns[i];
        if (!t) continue;
        MyString spoken(t->speaker);
        spoken.append(", at ");
        spoken.append(t->timestamp);
        spoken.append(", says: ");
        spoken.append(t->text);
        speechQueue.enqueue(spoken);
    }
    speakNextFromQueue();
}

void VoiceEngine::speakSingleText(const MyString& text) {
    if (!available && !init()) return;
    stop();
    if (text.isEmpty()) return;
    speechQueue.enqueue(text);
    speakNextFromQueue();
}

void VoiceEngine::stop() {
    speechQueue.clear();
    currentUtterance.clear();
    speakingNow = false;
    if (available && spVoicePtr != nullptr) {
        ISpVoice* voice = reinterpret_cast<ISpVoice*>(spVoicePtr);
        voice->Speak(nullptr, SPF_ASYNC | SPF_PURGEBEFORESPEAK, nullptr);
    }
}

void VoiceEngine::update() {
    if (!available || !spVoicePtr || !speakingNow) return;
    ISpVoice* voice = reinterpret_cast<ISpVoice*>(spVoicePtr);
    SPVOICESTATUS status;
    HRESULT hr = voice->GetStatus(&status, nullptr);
    if (SUCCEEDED(hr)) {
        if (status.dwRunningState == SPRS_DONE) {
            speakingNow = false;
            speakNextFromQueue();
        }
    }
}
