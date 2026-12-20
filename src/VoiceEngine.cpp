// VoiceEngine.cpp - Optional Windows SAPI 5 text-to-speech playback using Queue<MyString>.
// Keeps Win32 COM and <sapi.h> isolated here so the rest of the project stays clean.

#include "VoiceEngine.h"
#include "SystemUtils.h"
#include <objbase.h>
#include <sapi.h>

namespace {

// Strips inline citation markers like [1], [2] so spoken prose flows naturally.
MyString stripCitationTags(const MyString& raw) {
    MyString out;
    int n = raw.length();
    for (int i = 0; i < n; ++i) {
        if (raw[i] == '[' && i + 2 < n && myIsDigit(raw[i + 1])) {
            int j = i + 1;
            while (j < n && myIsDigit(raw[j])) ++j;
            if (j < n && raw[j] == ']') {
                i = j;
                continue;
            }
        }
        out.pushBack(raw[i]);
    }
    return out.trim();
}

} // namespace

VoiceEngine::VoiceEngine()
    : spVoicePtr(nullptr), comOwned(false), available(false), speaking(false) {}

VoiceEngine::~VoiceEngine() {
    shutdown();
}

bool VoiceEngine::init() {
    if (available && spVoicePtr != nullptr) return true;

    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (SUCCEEDED(hr)) {
        comOwned = true;
    } else if (hr != RPC_E_CHANGED_MODE) {
        available = false;
        return false;
    }

    ISpVoice* voice = nullptr;
    hr = CoCreateInstance(CLSID_SpVoice, nullptr, CLSCTX_ALL,
                          IID_ISpVoice, reinterpret_cast<void**>(&voice));
    if (FAILED(hr) || voice == nullptr) {
        if (comOwned) {
            CoUninitialize();
            comOwned = false;
        }
        available = false;
        return false;
    }

    voice->SetRate(0);
    voice->SetVolume(100);
    spVoicePtr = reinterpret_cast<void*>(voice);
    available = true;
    speaking = false;
    return true;
}

void VoiceEngine::shutdown() {
    stop();
    if (spVoicePtr != nullptr) {
        ISpVoice* voice = reinterpret_cast<ISpVoice*>(spVoicePtr);
        voice->Release();
        spVoicePtr = nullptr;
    }
    if (comOwned) {
        CoUninitialize();
        comOwned = false;
    }
    available = false;
    speaking = false;
}

void VoiceEngine::speakText(const MyString& text) {
    if (!available || spVoicePtr == nullptr) return;
    MyString clean = stripCitationTags(text);
    if (clean.isEmpty()) return;

    stop();
    speechQueue.enqueue(clean);
    update();
}

void VoiceEngine::stop() {
    speechQueue.clear();
    if (available && spVoicePtr != nullptr) {
        ISpVoice* voice = reinterpret_cast<ISpVoice*>(spVoicePtr);
        voice->Speak(L"", SPF_ASYNC | SPF_PURGEBEFORESPEAK, nullptr);
    }
    speaking = false;
}

void VoiceEngine::update() {
    if (!available || spVoicePtr == nullptr) {
        speaking = false;
        return;
    }

    ISpVoice* voice = reinterpret_cast<ISpVoice*>(spVoicePtr);
    SPVOICESTATUS status;
    if (SUCCEEDED(voice->GetStatus(&status, nullptr))) {
        speaking = (status.dwRunningState == SPRS_IS_SPEAKING);
    }

    if (!speaking && !speechQueue.isEmpty()) {
        MyString nextChunk;
        if (speechQueue.dequeue(nextChunk)) {
            wchar_t* wide = SysUtil::toWideAlloc(nextChunk);
            HRESULT hr = voice->Speak(wide, SPF_ASYNC | SPF_IS_NOT_XML, nullptr);
            delete[] wide;
            if (SUCCEEDED(hr)) speaking = true;
        }
    }
}
