@echo off
setlocal
echo ============================================================
echo CS-216 Project #2: AI-Powered Search ^& Recommendation System
echo Building Zero-STL C++17 Engine + SFML 3.0.2 GUI
echo ============================================================

REM Automatically add MSYS2 UCRT64 compiler & SFML DLLs if installed in default C:\msys64
if exist "C:\msys64\ucrt64\bin\g++.exe" (
    set "PATH=C:\msys64\ucrt64\bin;%PATH%"
)

where g++ >nul 2>nul
if errorlevel 1 (
    echo [ERROR] g++ not found. Install MSYS2 UCRT64 and SFML 3.0.2:
    echo         pacman -S --noconfirm mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-sfml
    exit /b 1
)

set CXX=g++
set CXXFLAGS=-std=c++17 -O2 -Wall -Wextra -Imodules -Isrc
set LIBS=-lsfml-graphics -lsfml-window -lsfml-system -lwinhttp -lsapi -lole32 -luuid

echo [1/2] Compiling Automated Test Suite (test_runner.exe)...
%CXX% %CXXFLAGS% src/test_runner.cpp src/TranscriptParser.cpp src/AppController.cpp src/GeminiClient.cpp src/VoiceEngine.cpp -o test_runner.exe -lwinhttp -lsapi -lole32 -luuid
if errorlevel 1 (
    echo [ERROR] Failed to compile test_runner.exe
    exit /b 1
)

echo [2/2] Compiling SFML GUI Application (app.exe)...
%CXX% %CXXFLAGS% src/main.cpp src/GUIManager.cpp src/TranscriptParser.cpp src/AppController.cpp src/GeminiClient.cpp src/VoiceEngine.cpp -o app.exe %LIBS%
if errorlevel 1 (
    echo [ERROR] Failed to compile app.exe
    exit /b 1
)

echo [SUCCESS] Built test_runner.exe and app.exe cleanly!
echo Run .\test_runner.exe for DS + Benchmark verification, or .\app.exe for the SFML GUI.
endlocal
