TARGET = tst_metadataenginetest
CONFIG += console
CONFIG -= app_bundle
TEMPLATE = app

include(../database-test.pri)

SOURCES += tst_metadataenginetest.cpp

SOURCES += ../../components/backupmanager.cpp
HEADERS += ../../components/backupmanager.h
