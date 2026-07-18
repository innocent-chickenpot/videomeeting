@echo off
REM Build portaudio v19.7.0 with Qt's 32-bit MinGW 7.3.0 in a clean PATH.
REM All 4 Windows backends (WMME/DirectSound/WASAPI/WDM-KS) compile fine
REM with MinGW 7.3. If WASAPI or WDM-KS ever breaks, append to cmake config:
REM   -DPA_USE_WASAPI=OFF  and/or  -DPA_USE_WDMKS=OFF
set PATH=D:\APP\qt\Qt5.12.11\Tools\mingw730_32\bin;D:\APP\CMake\bin;C:\Windows\system32;C:\Windows

cd /d D:\Study\videoMeeting\3rdparty\src\portaudio
if exist build rmdir /s /q build

cmake -S . -B build -G "MinGW Makefiles" ^
  -DCMAKE_BUILD_TYPE=Release ^
  -DCMAKE_INSTALL_PREFIX=D:/Study/videoMeeting/3rdparty/mingw73_32 ^
  -DPA_BUILD_SHARED=OFF ^
  -DPA_BUILD_STATIC=ON ^
  -DPA_BUILD_TESTS=OFF ^
  -DPA_BUILD_EXAMPLES=OFF
if errorlevel 1 exit /b 1

cmake --build build -j 8
if errorlevel 1 exit /b 1

cmake --install build
