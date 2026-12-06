QT += core gui testlib
CONFIG += c++20 testcase
TARGET = pulso_tests
TEMPLATE = app

INCLUDEPATH += ../src
HEADERS += ../src/guard.h ../src/monitor.h ../src/sampler.h ../src/theme.h ../src/translator.h
SOURCES += pulso_tests.cpp ../src/guard.cpp ../src/monitor.cpp ../src/sampler.cpp ../src/theme.cpp ../src/translator.cpp
DEFINES += SRCDIR=\\\"$$PWD\\\"
