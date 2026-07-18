@echo off
REM 纯净环境编译 webrtc-audio-processing v0.3.1 — 只用 Qt 配套的 32 位 MinGW 7.3.0
set PATH=D:\APP\qt\Qt5.12.11\Tools\mingw730_32\bin;D:\APP\CMake\bin;C:\Windows\system32;C:\Windows

cd /d D:\Study\videoMeeting\3rdparty\src\webrtc-audio-processing
if exist build rmdir /s /q build

cmake -S . -B build -G "MinGW Makefiles" ^
  -DCMAKE_BUILD_TYPE=Release ^
  -DCMAKE_INSTALL_PREFIX=D:/Study/videoMeeting/3rdparty/mingw73_32
if errorlevel 1 exit /b 1

cmake --build build -j 8
if errorlevel 1 exit /b 1

cmake --install build
