/*
 *  Copyright (c) 2012 Giorgio Wicklein <giowckln@gmail.com>
 */

//-----------------------------------------------------------------------------
// Hearders
//-----------------------------------------------------------------------------

#include "metadatapropertiesparser.h"
#include "cascadechoices.h"
#include "formwidgetvalidator.h"

#include <QtCore/QVariant>
#include <QtCore/QString>
#include <QtCore/QObject>
#include <QDate>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QStringList>
#include <QUrl>

#include <cmath>


//-----------------------------------------------------------------------------
// Public
//-----------------------------------------------------------------------------

FormWidgetValidator::FormWidgetValidator(const QString &metadataEditProperties,
                                         MetadataEngine::FieldType type) :
    m_parser(0), m_fieldType(MetadataEngine::TextType)
{
    m_fieldType = type;
    m_parser = new MetadataPropertiesParser(metadataEditProperties);
}

FormWidgetValidator::~FormWidgetValidator()
{
    if (m_parser)
        delete m_parser;
}

bool FormWidgetValidator::validate(const QVariant &inputData,
                                   QString &errorMessage)
{
    bool valid = true;

    switch (m_fieldType) {
    case MetadataEngine::TextType:
    case MetadataEngine::URLTextType:
    case MetadataEngine::EmailTextType:
        valid = validateTextType(inputData, errorMessage);
        break;
    case MetadataEngine::NumericType:
        valid = validateNumericType(inputData, errorMessage);
        break;
    case MetadataEngine::DateType:
    case MetadataEngine::CreationDateType:
    case MetadataEngine::ModDateType:
    case MetadataEngine::CheckboxType:
    case MetadataEngine::ComboboxType:
    case MetadataEngine::ProgressType:
    case MetadataEngine::ImageType:
    case MetadataEngine::FilesType:
        valid = true; //always valid
        break;
    default:
        valid = true;
    }

    return valid;
}


bool FormWidgetValidator::isStrict(const QString &editProperties)
{
    return MetadataPropertiesParser(editProperties).getValue("strict") == "1";
}

QString FormWidgetValidator::strictError(MetadataEngine::FieldType type,
                                         const QVariant &value,
                                         const QString &editProperties,
                                         const QString &displayProperties)
{
    MetadataPropertiesParser rules(editProperties);
    if (type == MetadataEngine::ComboboxType && CascadeChoices::enabled(displayProperties)) {
        const auto id = value.toString();
        if (id.isEmpty())
            return rules.getValue("noEmpty") == "1" ? QObject::tr("Choose a value.") : QString();
        if (!CascadeChoices::paths(CascadeChoices::tree(displayProperties)).contains(id))
            return QObject::tr("Choose a complete value from the pick list.");
        return {};
    }
    if (type == MetadataEngine::TextType) {
        MetadataPropertiesParser display(displayProperties);
        if (display.getValue("section") == "1" || display.getValue("button") == "1")
            return {};
    }
    if (rules.getValue("strict") != "1")
        return {};

    const QString text = value.toString().trimmed();
    bool integerOk;
    const int integer = text.toInt(&integerOk);
    const bool unset = text.isEmpty()
            || (type == MetadataEngine::ComboboxType && integerOk && integer == -1)
            || (type == MetadataEngine::ImageType && integerOk && integer == 0);
    if (unset)
        return rules.getValue("noEmpty") == "1" ? QObject::tr("Enter a value.") : QString();

    switch (type) {
    case MetadataEngine::TextType: {
        MetadataPropertiesParser display(displayProperties);
        if (display.getValue("phone") == "1") {
            static const QRegularExpression phoneChars(R"(\A[\d\s\-\+\(\)\.xXextEXT]+\z)");
            int digits = 0;
            for (const QChar &ch : text) {
                if (ch.isDigit())
                    ++digits;
            }
            if (!phoneChars.match(text).hasMatch() || digits < 3)
                return QObject::tr("Enter a valid phone number.");
        } else if (display.getValue("color") == "1") {
            static const QRegularExpression hexColor(R"(\A#(?:[0-9a-fA-F]{3}|[0-9a-fA-F]{6})\z)");
            const QStringList parts = text.split(',', Qt::SkipEmptyParts);
            if (parts.isEmpty())
                return QObject::tr("Enter a hex color such as #3B82F6.");
            for (const QString &part : parts) {
                if (!hexColor.match(part.trimmed()).hasMatch())
                    return QObject::tr("Enter hex color values such as #3B82F6.");
            }
        } else if (display.getValue("duration") == "1") {
            static const QRegularExpression clock(R"(\A\d{1,3}:[0-5]\d(?::[0-5]\d)?\z)");
            static const QRegularExpression human(R"(\A(?:(\d+)h)?\s*(?:(\d+)m)?\s*(?:(\d+)s)?\z)",
                                                  QRegularExpression::CaseInsensitiveOption);
            const bool isClock = clock.match(text).hasMatch();
            const auto hm = human.match(text);
            const bool isHuman = hm.hasMatch() && (!hm.captured(1).isEmpty()
                                                   || !hm.captured(2).isEmpty()
                                                   || !hm.captured(3).isEmpty());
            if (!isClock && !isHuman)
                return QObject::tr("Enter a duration such as 1h 30m, 45m, or 01:30:00.");
        } else if (display.getValue("dateRange") == "1") {
            static const QRegularExpression range(
                R"(\A(\d{4}-\d{2}-\d{2})\s*(?:\.\.|to|/)\s*(\d{4}-\d{2}-\d{2})\z)",
                QRegularExpression::CaseInsensitiveOption);
            const auto m = range.match(text);
            if (!m.hasMatch())
                return QObject::tr("Enter a date range such as 2026-01-01..2026-01-15.");
            const QDate start = QDate::fromString(m.captured(1), Qt::ISODate);
            const QDate end = QDate::fromString(m.captured(2), Qt::ISODate);
            if (!start.isValid() || !end.isValid() || start > end)
                return QObject::tr("Enter valid start and end dates with start on or before end.");
        } else if (display.getValue("uuid") == "1") {
            static const QRegularExpression uuidRe(
                R"(\A[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}\z)");
            if (!uuidRe.match(text).hasMatch())
                return QObject::tr("Enter a valid UUID.");
        } else if (display.getValue("subtable") == "1") {
            const auto doc = QJsonDocument::fromJson(text.toUtf8());
            if (!doc.isArray())
                return QObject::tr("Enter a JSON array of row objects.");
            for (const auto &entry : doc.array()) {
                if (!entry.isObject())
                    return QObject::tr("Each subtable row must be a JSON object.");
            }
        }
        break;
    }
    case MetadataEngine::NumericType: {
        bool ok;
        double number = text.toDouble(&ok);
        if (!ok || !std::isfinite(number))
            return QObject::tr("Enter a finite number.");
        break;
    }
    case MetadataEngine::DateType:
        if (!value.toDateTime().isValid())
            return QObject::tr("Enter a valid date and time.");
        break;
    case MetadataEngine::CheckboxType:
        if (value.type() != QVariant::Bool && (!integerOk || integer < 0 || integer > 1))
            return QObject::tr("Choose checked or unchecked.");
        break;
    case MetadataEngine::ComboboxType: {
        MetadataPropertiesParser display(displayProperties);
        const int itemCount = display.getValue("items").split(',', Qt::SkipEmptyParts).size();
        if (display.getValue("multiSelect") == "1") {
            for (const QString &part : text.split(',', Qt::SkipEmptyParts)) {
                bool ok = false;
                const int idx = part.trimmed().toInt(&ok);
                if (!ok || idx < 0 || idx >= itemCount)
                    return QObject::tr("Choose valid tags from the list.");
            }
        } else if (!integerOk || integer < 0 || integer >= itemCount) {
            return QObject::tr("Choose an item from the list.");
        }
        break;
    }
    case MetadataEngine::ProgressType: {
        MetadataPropertiesParser display(displayProperties);
        bool boundOk;
        int maximum = display.getValue("max").toInt(&boundOk);
        if (!boundOk || maximum <= 0)
            maximum = (display.getValue("rating") == "1") ? 5 : 100;
        if (!integerOk || integer < 0 || integer > maximum)
            return QObject::tr("Enter a whole number between 0 and %1.").arg(maximum);
        break;
    }
    case MetadataEngine::ImageType:
        if (!integerOk || integer <= 0)
            return QObject::tr("Choose an image attachment.");
        break;
    case MetadataEngine::FilesType: {
        QString ids = text;
        if (ids.endsWith(','))
            ids.chop(1);
        for (const QString &id : ids.split(',')) {
            bool ok;
            const int file = id.toInt(&ok);
            if (!ok || file <= 0)
                return QObject::tr("Choose valid file attachments.");
        }
        break;
    }
    case MetadataEngine::URLTextType: {
        const QUrl url(text, QUrl::StrictMode);
        if (!url.isValid() || (url.scheme() != "http" && url.scheme() != "https") || url.host().isEmpty())
            return QObject::tr("Enter a full web address beginning with https:// or http://.");
        break;
    }
    case MetadataEngine::EmailTextType: {
        static const QRegularExpression email(R"(\A[^\s@]+@[^\s@.]+(?:\.[^\s@.]+)+\z)");
        if (!email.match(text).hasMatch())
            return QObject::tr("Enter an email address such as name@example.com.");
        break;
    }
    default:
        break;
    }
    return {};
}


//-----------------------------------------------------------------------------
// Private
//-----------------------------------------------------------------------------

bool FormWidgetValidator::validateTextType(const QVariant &inputData,
                                           QString &errorMessage)
{
    bool valid = true;
    QString v;

    //check no empty property
    v = m_parser->getValue("noEmpty");
    if (v == "1" && inputData.toString().isEmpty()) {
        valid = false;
        errorMessage.append(QObject::tr("Required field: empty values not allowed\n"));
    }

    return valid;
}

bool FormWidgetValidator::validateNumericType(const QVariant &inputData,
                                              QString &errorMessage)
{
    bool valid = true;
    QString v;
    QString inputString = inputData.toString();

    //check if numeric
    if (!inputString.isEmpty()) { //allow empty values
        bool ok;
        inputString.toDouble(&ok);
        if (!ok) {
            errorMessage.append(QObject::tr("Enter a valid number."));
            valid = false;
        }
    }

    //check no empty property
    v = m_parser->getValue("noEmpty");
    if (v == "1" && inputString.isEmpty()) {
        valid = false;
        errorMessage.append(QObject::tr("Required field: empty values not allowed\n"));
    }

    return valid;
}
