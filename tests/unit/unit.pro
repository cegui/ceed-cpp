QT += core gui widgets xml testlib

!versionAtLeast(QT_VERSION, 6.2.0): error("CEED requires Qt 6.2 or newer")

TARGET = ceed_tests
TEMPLATE = app
CONFIG += c++17 console testcase
CONFIG -= app_bundle

DEFINES += QT_DEPRECATED_WARNINGS

INCLUDEPATH += ../..

SOURCES += \
    test_ceed.cpp \
    ../../src/cegui/CEGUIProject.cpp \
    ../../src/cegui/CEGUIProjectItem.cpp \
    ../../src/ui/NumericValueItem.cpp \
    ../../src/util/Settings.cpp \
    ../../src/util/SettingsCategory.cpp \
    ../../src/util/SettingsSection.cpp \
    ../../src/util/SettingsEntry.cpp

HEADERS += \
    ../../src/cegui/CEGUIProject.h \
    ../../src/cegui/CEGUIProjectItem.h \
    ../../src/ui/NumericValueItem.h \
    ../../src/util/Settings.h \
    ../../src/util/SettingsCategory.h \
    ../../src/util/SettingsSection.h \
    ../../src/util/SettingsEntry.h
