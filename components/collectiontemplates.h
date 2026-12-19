#pragma once
#include "metadataengine.h"

struct CollectionTemplate {
    QString name;
    QString description;
    QString iconName;
    QVector<MetadataEngine::FieldDefinition> fields;
};

QVector<CollectionTemplate> builtInTemplates();
int createFromTemplate(const CollectionTemplate &tpl, const QString &name, bool &shortcutsSaved);
