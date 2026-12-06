# pulso: temperature, CPU, memory and network monitor for Omarchy.
QT += core gui qml quick quickcontrols2

CONFIG += c++20 release
TARGET = pulso
TEMPLATE = app

INCLUDEPATH += src

HEADERS += \
    src/guard.h \
    src/monitor.h \
    src/sampler.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/guard.cpp \
    src/monitor.cpp \
    src/sampler.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
