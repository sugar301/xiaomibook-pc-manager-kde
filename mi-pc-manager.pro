QT += core gui widgets qml quick quickcontrols2 dbus

CONFIG += c++17
TARGET = mi-pc-manager
TEMPLATE = app

HAVE_LAYER_SHELL_HEADERS =
exists(/usr/include/LayerShellQt/window.h) {
    HAVE_LAYER_SHELL_HEADERS = 1
}
exists($$[QT_INSTALL_PREFIX]/include/LayerShellQt/window.h) {
    HAVE_LAYER_SHELL_HEADERS = 1
}
!isEmpty(HAVE_LAYER_SHELL_HEADERS) {
    DEFINES += HAVE_LAYER_SHELL_QT
    LIBS += -lLayerShellQtInterface
}

SOURCES += \
    src/main.cpp \
    src/systembackend.cpp \
    src/adapters.cpp

HEADERS += \
    src/systembackend.h \
    src/adapters.h

RESOURCES += resources.qrc

QMAKE_CXXFLAGS += -Wall -Wextra

target.path = /usr/local/bin
INSTALLS += target
