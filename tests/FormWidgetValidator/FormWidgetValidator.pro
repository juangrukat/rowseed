#-------------------------------------------------
#
# Project created by QtCreator 2012-07-04T11:38:55
#
#-------------------------------------------------

QT       += testlib

QT       -= gui

TARGET = tst_formwidgetvalidatortest
CONFIG   += console
CONFIG   -= app_bundle

TEMPLATE = app


SOURCES += tst_formwidgetvalidatortest.cpp \
    ../../utils/formwidgetvalidator.cpp \
    ../../utils/cascadechoices.cpp \
    ../../utils/metadatapropertiesparser.cpp
DEFINES += SRCDIR=\\\"$$PWD/\\\"

HEADERS += \
    ../../utils/formwidgetvalidator.h \
    ../../utils/metadatapropertiesparser.h
