#pragma once
#include <QJsonObject>

namespace compositor {
void validateLayerDetails(const QJsonObject &layer,int version);
void validateProjectDetails(const QJsonObject &project);
void validateGradient(const QJsonObject &gradient,bool geometry);
}
