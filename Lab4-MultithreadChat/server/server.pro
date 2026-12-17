QT += core gui network widgets

TARGET = chatserver
TEMPLATE = app
CONFIG += c++11

SOURCES += main.cpp \
           serverwindow.cpp \
           chatserver.cpp \
           clienttask.cpp \
           sessionregistry.cpp

HEADERS += serverwindow.h \
           chatserver.h \
           clienttask.h \
           sessionregistry.h

# MSVC 下源文件按 UTF-8 编译，保证中文字符串常量正确
msvc: QMAKE_CXXFLAGS += /utf-8