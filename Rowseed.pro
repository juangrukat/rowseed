#-------------------------------------------------
#
# Project created by QtCreator 2012-03-22T23:00:55
#
#-------------------------------------------------

QT       += core gui sql network svg widgets printsupport multimedia concurrent

win32:lessThan(QT_MAJOR_VERSION, 6) {
    QT += winextras
}

macx {
    TARGET = Rowseed
    VERSION = 2.10.0
    QMAKE_INFO_PLIST = resources/Rowseed-Info.plist
    OBJECTIVE_SOURCES += widgets/macsystemsymbol.mm
}

win32 {
    TARGET = Rowseed
}

unix:!macx {
    TARGET = rowseed
}


TEMPLATE = app


SOURCES += main.cpp\
        widgets/mainwindow.cpp \
    widgets/workspaceicons.cpp \
    utils/definitionholder.cpp \
    utils/materialtheme.cpp \
    views/formview/formview.cpp \
    components/formlayoutmatrix.cpp \
    widgets/form_widgets/abstractformwidget.cpp \
    widgets/form_widgets/testformwidget.cpp \
    views/formview/droprectwidget.cpp \
    views/formview/selectrectwidget.cpp \
    views/formview/resizedotwidget.cpp \
    widgets/viewtoolbarwidget.cpp \
    widgets/searchlineedit.cpp \
    widgets/dockwidget.cpp \
    views/tableview/tableview.cpp \
    components/metadataengine.cpp \
    models/standardmodel.cpp \
    models/collectionlistmodel.cpp \
    components/databasemanager.cpp \
    components/workspaceapi.cpp \
    components/collectionpreferences.cpp \
    components/workspacesocket.cpp \
    views/tableview/tableviewdelegate.cpp \
    components/settingsmanager.cpp \
    views/collectionlistview/collectionlistview.cpp \
    widgets/form_widgets/textformwidget.cpp \
    utils/platformcolorservice.cpp \
    widgets/form_widgets/numberformwidget.cpp \
    widgets/textarea.cpp \
    utils/metadatapropertiesparser.cpp \
    utils/formwidgetvalidator.cpp \
    utils/formulaevaluator.cpp \
    utils/cascadechoices.cpp \
    views/cardview/cardview.cpp \
    widgets/tablesummarybar.cpp \
    widgets/filterbuilderdialog.cpp \
    widgets/templatedialog.cpp \
    widgets/cascadepicker.cpp \
    widgets/field_widgets/cascadefieldwizard.cpp \
    views/formview/emptyformwidget.cpp \
    widgets/field_widgets/addfielddialog.cpp \
    widgets/field_widgets/abstractfieldwizard.cpp \
    widgets/field_widgets/textfieldwizard.cpp \
    widgets/field_widgets/numberfieldwizard.cpp \
    components/undocommands.cpp \
    views/collectionlistview/collectionviewdelegate.cpp \
    utils/formviewlayoutstate.cpp \
    components/backupmanager.cpp \
    components/filemanager.cpp \
    components/audiocapture.cpp \
    utils/qtsingleapplication/qtsinglecoreapplication.cpp \
    utils/qtsingleapplication/qtsingleapplication.cpp \
    utils/qtsingleapplication/qtlockedfile.cpp \
    utils/qtsingleapplication/qtlockedfile_win.cpp \
    utils/qtsingleapplication/qtlockedfile_unix.cpp \
    utils/qtsingleapplication/qtlocalpeer.cpp \
    widgets/preferencesdialog.cpp \
    widgets/backupdialog.cpp \
    widgets/form_widgets/checkboxformwidget.cpp \
    widgets/field_widgets/checkboxfieldwizard.cpp \
    widgets/form_widgets/imageformwidget.cpp \
    widgets/field_widgets/imagefieldwizard.cpp \
    views/tableview/editors/imagetypeeditor.cpp \
    components/updatemanager.cpp \
    widgets/form_widgets/comboboxformwidget.cpp \
    widgets/field_widgets/comboboxfieldwizard.cpp \
    widgets/form_widgets/progressformwidget.cpp \
    widgets/field_widgets/progressfieldwizard.cpp \
    widgets/form_widgets/filesformwidget.cpp \
    widgets/field_widgets/filesfieldwizard.cpp \
    views/tableview/editors/filestypeeditor.cpp \
    widgets/field_widgets/datefieldwizard.cpp \
    widgets/form_widgets/dateformwidget.cpp \
    widgets/field_widgets/creationdatefieldwizard.cpp \
    widgets/form_widgets/creationdateformwidget.cpp \
    widgets/field_widgets/moddatefieldwizard.cpp \
    widgets/form_widgets/moddateformwidget.cpp \
    utils/collectionfieldcleaner.cpp \
    components/alarmmanager.cpp \
    widgets/alarmlistdialog.cpp \
    widgets/printdialog.cpp \
    widgets/exportdialog.cpp \
    widgets/importdialog.cpp \
    widgets/aboutdialog.cpp \
    widgets/form_widgets/urlformwidget.cpp \
    widgets/field_widgets/urlfieldwizard.cpp \
    widgets/field_widgets/emailfieldwizard.cpp \
    widgets/form_widgets/emailformwidget.cpp \
    widgets/upgradesuccessdialog.cpp

HEADERS  += widgets/mainwindow.h \
    widgets/workspaceicons.h \
    utils/definitionholder.h \
    utils/materialtheme.h \
    views/formview/formview.h \
    components/formlayoutmatrix.h \
    widgets/form_widgets/abstractformwidget.h \
    widgets/form_widgets/testformwidget.h \
    views/formview/droprectwidget.h \
    views/formview/selectrectwidget.h \
    views/formview/resizedotwidget.h \
    widgets/viewtoolbarwidget.h \
    widgets/searchlineedit.h \
    widgets/dockwidget.h \
    views/tableview/tableview.h \
    components/metadataengine.h \
    models/standardmodel.h \
    models/collectionlistmodel.h \
    components/databasemanager.h \
    components/workspaceapi.h \
    components/collectionpreferences.h \
    components/workspacesocket.h \
    views/tableview/tableviewdelegate.h \
    components/settingsmanager.h \
    views/collectionlistview/collectionlistview.h \
    widgets/form_widgets/textformwidget.h \
    utils/platformcolorservice.h \
    widgets/form_widgets/numberformwidget.h \
    widgets/textarea.h \
    utils/metadatapropertiesparser.h \
    utils/formwidgetvalidator.h \
    utils/formulaevaluator.h \
    utils/cascadechoices.h \
    views/cardview/cardview.h \
    widgets/tablesummarybar.h \
    widgets/filterbuilderdialog.h \
    widgets/templatedialog.h \
    widgets/cascadepicker.h \
    widgets/field_widgets/cascadefieldwizard.h \
    views/formview/emptyformwidget.h \
    widgets/field_widgets/addfielddialog.h \
    widgets/field_widgets/abstractfieldwizard.h \
    widgets/field_widgets/textfieldwizard.h \
    widgets/field_widgets/numberfieldwizard.h \
    components/undocommands.h \
    views/collectionlistview/collectionviewdelegate.h \
    utils/formviewlayoutstate.h \
    components/backupmanager.h \
    components/filemanager.h \
    components/audiocapture.h \
    utils/qtsingleapplication/qtsinglecoreapplication.h \
    utils/qtsingleapplication/qtsingleapplication.h \
    utils/qtsingleapplication/qtlockedfile.h \
    utils/qtsingleapplication/qtlocalpeer.h \
    widgets/preferencesdialog.h \
    widgets/backupdialog.h \
    widgets/form_widgets/checkboxformwidget.h \
    widgets/field_widgets/checkboxfieldwizard.h \
    widgets/form_widgets/imageformwidget.h \
    widgets/field_widgets/imagefieldwizard.h \
    views/tableview/editors/imagetypeeditor.h \
    components/updatemanager.h \
    widgets/form_widgets/comboboxformwidget.h \
    widgets/field_widgets/comboboxfieldwizard.h \
    widgets/form_widgets/progressformwidget.h \
    widgets/field_widgets/progressfieldwizard.h \
    widgets/form_widgets/filesformwidget.h \
    widgets/field_widgets/filesfieldwizard.h \
    views/tableview/editors/filestypeeditor.h \
    widgets/field_widgets/datefieldwizard.h \
    widgets/form_widgets/dateformwidget.h \
    widgets/field_widgets/creationdatefieldwizard.h \
    widgets/form_widgets/creationdateformwidget.h \
    widgets/field_widgets/moddatefieldwizard.h \
    widgets/form_widgets/moddateformwidget.h \
    utils/collectionfieldcleaner.h \
    components/alarmmanager.h \
    widgets/alarmlistdialog.h \
    widgets/printdialog.h \
    widgets/exportdialog.h \
    widgets/importdialog.h \
    widgets/aboutdialog.h \
    widgets/form_widgets/urlformwidget.h \
    widgets/field_widgets/urlfieldwizard.h \
    widgets/field_widgets/emailfieldwizard.h \
    widgets/form_widgets/emailformwidget.h \
    widgets/upgradesuccessdialog.h

RESOURCES += \
    resources/resources.qrc

FORMS += \
    ui/textfieldwizard.ui \
    ui/addfielddialog.ui \
    ui/numberfieldwizard.ui \
    ui/preferencesdialog.ui \
    ui/backupdialog.ui \
    ui/checkboxfieldwizard.ui \
    ui/imagefieldwizard.ui \
    ui/comboboxfieldwizard.ui \
    ui/progressfieldwizard.ui \
    ui/filesfieldwizard.ui \
    ui/datefieldwizard.ui \
    ui/creationdatefieldwizard.ui \
    ui/moddatefieldwizard.ui \
    ui/alarmlistdialog.ui \
    ui/printdialog.ui \
    ui/exportdialog.ui \
    ui/importdialog.ui \
    ui/aboutdialog.ui \
    ui/urlfieldwizard.ui \
    ui/emailfieldwizard.ui \
    widgets/upgradesuccessdialog.ui

TRANSLATIONS = stuff/translations/rowseed_de.ts \
    stuff/translations/rowseed_it.ts \
    stuff/translations/rowseed_fr.ts \
    stuff/translations/rowseed_pl.ts

ICON = resources/images/icons/rowseed.icns # for mac
RC_FILE = resources/rowseed.rc # for windows

CONFIG += c++17
greaterThan(QT_MAJOR_VERSION, 5): QT += core5compat

SOURCES += components/organizer.cpp
HEADERS += components/organizer.h
macx {
    OBJECTIVE_SOURCES += components/classify.mm
    LIBS += -framework Vision
}
SOURCES += widgets/exploredialog.cpp
HEADERS += widgets/exploredialog.h
HEADERS += utils/csvreader.h

SOURCES += components/collectiontemplates.cpp
HEADERS += components/collectiontemplates.h

SOURCES += widgets/mcpsetuppage.cpp widgets/browsercapturepage.cpp
HEADERS += widgets/mcpsetuppage.h widgets/browsercapturepage.h

SOURCES += components/recordreferences.cpp components/schemaviews.cpp
HEADERS += components/recordreferences.h components/schemaviews.h
