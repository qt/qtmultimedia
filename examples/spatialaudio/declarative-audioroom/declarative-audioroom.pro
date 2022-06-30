TEMPLATE=app
TARGET=declarative-audioroom

QT += quick qml multimedia spatialaudio

SOURCES += main.cpp
RESOURCES += declarative-audioroom.qrc

target.path = $$[QT_INSTALL_EXAMPLES]/spatialaudio/declarative-audioroom
INSTALLS += target
