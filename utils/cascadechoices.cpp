#include "cascadechoices.h"
#include "metadatapropertiesparser.h"

#include <QJsonDocument>
#include <QJsonObject>

namespace {
void collect(const QJsonArray &choices, const QString &parent, QMap<QString, QString> &result)
{
    for (const auto &entry : choices) {
        const auto node = entry.toObject();
        const auto label = node.value("label").toString();
        const auto id = node.value("id").toString();
        if (label.isEmpty() || id.isEmpty())
            continue;
        const auto path = parent.isEmpty() ? label : parent + " › " + label;
        const auto children = node.value("children").toArray();
        if (children.isEmpty())
            result.insert(id, path);
        else
            collect(children, path, result);
    }
}
}

bool CascadeChoices::enabled(const QString &properties)
{
    return !MetadataPropertiesParser(properties).getValue("cascade").isEmpty();
}

QJsonArray CascadeChoices::tree(const QString &properties)
{
    const auto value = MetadataPropertiesParser(properties).getValue("cascade");
    return QJsonDocument::fromJson(QByteArray::fromBase64(value.toLatin1())).array();
}

QString CascadeChoices::encode(const QJsonArray &choices)
{
    return "cascade:" + QString::fromLatin1(QJsonDocument(choices).toJson(QJsonDocument::Compact).toBase64()) + ";";
}

QMap<QString, QString> CascadeChoices::paths(const QJsonArray &choices)
{
    QMap<QString, QString> result;
    collect(choices, {}, result);
    return result;
}

QMap<QString, QString> CascadeChoices::labels(const QString &display)
{
    if (CascadeChoices::enabled(display))
        return CascadeChoices::paths(CascadeChoices::tree(display));
    QMap<QString, QString> labels;
    for (auto item : MetadataPropertiesParser(display).getValue("items").split(',', Qt::SkipEmptyParts)) {
        item.replace("\\comma", ",").replace("\\colon", ":").replace("\\semicolon", ";")
                .replace("\\doublequote", "\"").replace("\\singlequote", "'");
        labels.insert(QString::number(labels.size()), item);
    }
    return labels;
}
