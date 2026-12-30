/*
 *  Copyright (c) 2012 Giorgio Wicklein <giowckln@gmail.com>
 */

//-----------------------------------------------------------------------------
// Hearders
//-----------------------------------------------------------------------------

#include "definitionholder.h"

#include <QtCore/QString>
#include <QtCore/QDate>


//-----------------------------------------------------------------------------
// Static variables initialization
//-----------------------------------------------------------------------------

QString DefinitionHolder::VERSION = "2.10.0";
QString DefinitionHolder::NAME = "Rowseed";
QString DefinitionHolder::SETTINGS_NAME = "Rowseed";
QString DefinitionHolder::COMPANY = "Rowseed";
QString DefinitionHolder::DOMAIN_NAME = "rowseed.org";
QString DefinitionHolder::UPDATE_URL = "";
QString DefinitionHolder::DOWNLOAD_URL = "";
QString DefinitionHolder::HELP_URL = "";
QString DefinitionHolder::DONATE_URL = "";
int DefinitionHolder::SOFTWARE_BUILD = 14;
int DefinitionHolder::DATABASE_VERSION = 4;
bool DefinitionHolder::APP_STORE = false;
bool DefinitionHolder::APPIMAGE_LINUX = false;
bool DefinitionHolder::WIN_PORTABLE = false;
bool DefinitionHolder::SNAP_LINUX = false;
QString DefinitionHolder::COPYRIGHT =
        QString("Copyright &copy; %1 Rowseed Contributors (GNU AGPLv3)"
                "<br />Based on Symphytum &copy; 2012-2020 GIOWISYS Software UG &amp; Symphytum Developers (BSD-2-Clause)")
        .arg(QDate::currentDate().toString("yyyy"));

