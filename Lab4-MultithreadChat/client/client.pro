QT += core gui network widgets

TARGET = chatclient
TEMPLATE = app
CONFIG += c++11

SOURCES += main.cpp \
           clientwindow.cpp \
           chatsocket.cpp

HEADERS += clientwindow.h \
           chatsocket.h

msvc: QMAKE_CXXFLAGS += /utf-8