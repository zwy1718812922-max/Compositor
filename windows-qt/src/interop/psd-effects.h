#pragma once
#include <QJsonObject>
namespace compositor::psd {
QJsonObject parseEffectDefinitions(const QJsonObject &descriptor);
QJsonObject effectDefinitionsDescriptor(const QJsonObject &effects);
}
