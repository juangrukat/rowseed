CONFIG += c++17
QT += sql widgets testlib

SOURCES += \
    $$PWD/../components/alarmmanager.cpp \
    $$PWD/../components/databasemanager.cpp \
    $$PWD/../components/filemanager.cpp \
    $$PWD/../components/metadataengine.cpp \
    $$PWD/../components/settingsmanager.cpp \
    $$PWD/../components/workspaceapi.cpp \
    $$PWD/../components/collectionpreferences.cpp \
    $$PWD/../models/standardmodel.cpp \
    $$PWD/../utils/definitionholder.cpp \
    $$PWD/../utils/formwidgetvalidator.cpp \
    $$PWD/../utils/formulaevaluator.cpp \
    $$PWD/../utils/cascadechoices.cpp \
    $$PWD/../utils/metadatapropertiesparser.cpp

HEADERS += \
    $$PWD/../components/alarmmanager.h \
    $$PWD/../components/filemanager.h \
    $$PWD/../components/metadataengine.h \
    $$PWD/../models/standardmodel.h

RESOURCES += $$PWD/../resources/resources.qrc

SOURCES += $$PWD/../components/collectiontemplates.cpp
HEADERS += $$PWD/../components/collectiontemplates.h
SOURCES += $$PWD/../components/organizer.cpp

SOURCES += $$PWD/../components/recordreferences.cpp $$PWD/../components/schemaviews.cpp
HEADERS += $$PWD/../components/recordreferences.h $$PWD/../components/schemaviews.h
