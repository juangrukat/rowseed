TARGET = tst_databasemanagertest
CONFIG += console
CONFIG -= app_bundle
TEMPLATE = app

include(../database-test.pri)

SOURCES += tst_databasemanagertest.cpp \
    ../../components/backupmanager.cpp
HEADERS += ../../components/backupmanager.h
