@echo off
REM 纯净环境编译 opus — 只用 Qt 配套的 32 位 MinGW 7.3.0
set PATH=D:\APP\qt\Qt5.12.11\Tools\mingw730_32\bin;D:\APP\CMake\bin;C:\Windows\system32;C:\Windows

cd /d D:\Study\videoMeeting\3rdparty\src\opus
if exist build rmdir /s /q build

cmake -S . -B build -G "MinGW Makefiles" ^
  -DCMAKE_BUILD_TYPE=Release ^
  -DCMAKE_INSTALL_PREFIX=D:/Study/videoMeeting/3rdparty/mingw73_32 ^
  -DOPUS_STACK_PROTECTOR=OFF ^
  -DOPUS_BUILD_TESTING=OFF ^
  -DOPUS_BUILD_PROGRAMS=OFF
if errorlevel 1 exit /b 1

cmake --build build -j 8
if errorlevel 1 exit /b 1

cmake --install build
