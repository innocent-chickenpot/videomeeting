QT       += core gui

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++11

SOURCES += \
    ckernel.cpp \
    logindialog.cpp \
    main.cpp \
    maindialog.cpp \
    createroomdialog.cpp \
    joinroomdialog.cpp \
    meetingdialog.cpp \
    audio/AudioEngine.cpp \
    audio/AudioProcessor.cpp \
    audio/AudioCodec.cpp \
    audio/JitterBuffer.cpp \
    audio/AudioMixer.cpp

HEADERS += \
    ckernel.h \
    logindialog.h \
    maindialog.h \
    createroomdialog.h \
    joinroomdialog.h \
    meetingdialog.h \
    audio/AudioEngine.h \
    audio/AudioProcessor.h \
    audio/AudioCodec.h \
    audio/JitterBuffer.h \
    audio/AudioMixer.h

FORMS += \
    logindialog.ui \
    maindialog.ui \
    createroomdialog.ui \
    joinroomdialog.ui \
    meetingdialog.ui

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target

include(./netapi/netapi.pri)
include(../../uiapi/uiapi/uiapi.pri)

INCLUDEPATH += ./netapi/
INCLUDEPATH += ../../uiapi/uiapi/
INCLUDEPATH += ./audio/

# 音频第三方库 (mingw73_32 本地编译)
THIRDPARTY_ROOT = $$PWD/../../../3rdparty/mingw73_32

INCLUDEPATH += $$THIRDPARTY_ROOT/include
INCLUDEPATH += $$THIRDPARTY_ROOT/include/opus
INCLUDEPATH += $$THIRDPARTY_ROOT/include/webrtc_audio_processing

LIBS += -L$$THIRDPARTY_ROOT/lib
LIBS += -lportaudio -lopus -lwebrtc_audio_processing

# portaudio Windows 后端依赖（WMME + DS + WASAPI + WDMKS）
LIBS += -lwinmm -ldsound -lole32 -luuid -lsetupapi
