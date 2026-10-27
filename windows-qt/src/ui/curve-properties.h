#pragma once
#include "domain/document.h"
#include <functional>
class QWidget;
namespace compositor {QWidget *curveProperties(QWidget *parent,std::shared_ptr<Document> document,QString layer,const std::function<void()> &changed);}
