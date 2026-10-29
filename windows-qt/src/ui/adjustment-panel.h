#pragma once
#include "domain/document.h"
#include <QWidget>
#include <QTimer>
#include <functional>
class QVBoxLayout;
class QStackedWidget;
class QTabBar;
class QLabel;
class QPushButton;
class QCheckBox;
namespace compositor {
class AdjustmentPanel final:public QWidget {
public:
    explicit AdjustmentPanel(QWidget *parent=nullptr);
    ~AdjustmentPanel() override;
    void setDocument(std::shared_ptr<Document> document);
    std::function<void(const QString &)> create,error;
    std::function<void()> changed,previewChanged;
protected:
    bool eventFilter(QObject *,QEvent *) override;
    void hideEvent(QHideEvent *) override;
private:
    std::shared_ptr<Document> document_;
    QString layer_,kind_;
    QJsonObject values_;
    quint64 serial_=0;
    bool editing_=false,comparing_=false,updating_=false;
    QWidget *fields_=nullptr,*body_=nullptr;
    QVBoxLayout *bodyLayout_=nullptr;
    QTabBar *tabs_=nullptr;
    QStackedWidget *pages_=nullptr;
    QLabel *title_=nullptr,*hint_=nullptr;
    QPushButton *reset_=nullptr,*compare_=nullptr;
    QCheckBox *visible_=nullptr;
    QTimer settle_;
    void rebuild();
    void changeValues(QJsonObject values);
    void finish(bool cancel=false);
    void compare(bool active);
    bool ownsTransaction()const;
};
}
