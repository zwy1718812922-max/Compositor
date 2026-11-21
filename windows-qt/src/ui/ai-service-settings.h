#pragma once
#include <QWidget>
#include <QSettings>
#include <array>
class QLineEdit; class QCheckBox; class QLabel;
namespace compositor {
class AiServiceSettings : public QWidget {
public:
    explicit AiServiceSettings(QSettings *settings,QWidget *parent=nullptr);
    bool save();
private:
    struct Fields {QString provider;QLineEdit *endpoint=nullptr,*model=nullptr,*key=nullptr;QCheckBox *remove=nullptr;QLabel *status=nullptr;};
    QSettings *settings_;
    std::array<Fields,3> fields_;
};
}
