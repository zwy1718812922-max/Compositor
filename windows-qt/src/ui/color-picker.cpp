#include "editor-number.h"
#include "color-picker-layout.h"
#include "dialog-layout.h"
#include "color-picker.h"
#include "main-window.h"
#include "domain/color-values.h"
#include <QColorDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QEventLoop>
#include <QFile>
#include <QDir>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>

namespace compositor {
static QString s(const char *value){return QString::fromLatin1(value);}
QColor chooseNativeColor(const QColor &initialValue,QWidget *parent,const QString &title,const QString &role,const std::function<void(QColor)> &preview,bool screen){
    const QColor initial=initialValue;
    const QPointer<QWidget> owner=parent;QPointer<MainWindow> window;for(auto *widget=parent;widget;widget=widget->parentWidget())if(auto *main=dynamic_cast<MainWindow *>(widget)){window=main;break;}
    auto profile=window&&window->canvas()?window->canvas()->document()->snapshot().colorProfile:std::shared_ptr<ColorProfile>();
    if(!profile){QFile file(QDir(qEnvironmentVariable("WINDIR",s("C:/Windows"))).filePath(s("System32/spool/drivers/color/RSWOP.icm")));if(file.open(QIODevice::ReadOnly)&&file.size()<=4*1024*1024){try{profile=ColorProfile::create(file.readAll());}catch(const std::exception &){}}}
    QPointer<QColorDialog> dialog=new QColorDialog(initial,parent);dialog->setObjectName(s("native-color-picker"));dialog->setWindowTitle(title);dialog->setOption(QColorDialog::DontUseNativeDialog);dialog->setAttribute(Qt::WA_DeleteOnClose,false);
    auto *advanced=new QGroupBox(QStringLiteral("Lab D50 / CMYK"),dialog);auto *form=new QFormLayout(advanced);std::array<QDoubleSpinBox *,3> lab;std::array<QDoubleSpinBox *,4> cmyk;
    const auto row=[&](const QString &label,int count,auto &fields,double lo,double hi,const QStringList &names){auto *body=new QWidget(advanced);auto *layout=new QHBoxLayout(body);layout->setContentsMargins(0,0,0,0);for(int i=0;i<count;++i){auto *field=new EditorNumber(body);field->setObjectName(s("picker-")+names[i]);field->setRange(lo,hi);field->setDecimals(2);field->setPrefix(names[i]+s(" "));fields[size_t(i)]=field;layout->addWidget(field);}form->addRow(label,body);};
    row(s("Lab"),3,lab,-128,127,{s("L"),s("a"),s("b")});lab[0]->setRange(0,100);row(s("CMYK %"),4,cmyk,0,100,{s("C"),s("M"),s("Y"),s("K")});form->addRow(new QLabel(profile?QStringLiteral("CMYK：%1").arg(profile->name()):QStringLiteral("CMYK：通用换算（无 ICC）"),advanced));dialog->layout()->addWidget(advanced);
    const auto sync=[=](QColor color){const auto l=pickerLab(color);const auto c=pickerCmyk(color,profile);for(size_t i=0;i<3;++i){const QSignalBlocker block(lab[i]);lab[i]->setValue(l[i]);}for(size_t i=0;i<4;++i){const QSignalBlocker block(cmyk[i]);cmyk[i]->setValue(c[i]);}};sync(initial);
    for(auto *field:lab)QObject::connect(field,&QDoubleSpinBox::valueChanged,dialog,[=]{if(dialog)dialog->setCurrentColor(pickerFromLab({lab[0]->value(),lab[1]->value(),lab[2]->value()}));});
    for(auto *field:cmyk)QObject::connect(field,&QDoubleSpinBox::valueChanged,dialog,[=]{if(dialog)dialog->setCurrentColor(pickerFromCmyk({cmyk[0]->value(),cmyk[1]->value(),cmyk[2]->value(),cmyk[3]->value()},profile));});
    QObject::connect(dialog,&QColorDialog::currentColorChanged,dialog,[=](QColor color){sync(color);if(preview&&(!parent||owner))preview(color);});
    auto *tools=new QWidget(dialog);auto *buttons=new QHBoxLayout(tools);buttons->setContentsMargins(0,0,0,0);auto *reset=new QPushButton(QStringLiteral("恢复原色"),tools),*add=new QPushButton(QStringLiteral("加入色板"),tools),*canvasPick=new QPushButton(QStringLiteral("从画布取色"),tools);reset->setObjectName(s("picker-reset"));add->setObjectName(s("picker-add-swatch"));canvasPick->setObjectName(s("picker-canvas"));for(auto *button:{reset,add,canvasPick})buttons->addWidget(button);dialog->layout()->addWidget(tools);
    QObject::connect(reset,&QPushButton::clicked,dialog,[=]{if(dialog)dialog->setCurrentColor(initial);});add->setEnabled(window);canvasPick->setEnabled(window&&window->canvas());
    auto *scroll=new QScrollArea(dialog);scroll->setObjectName(s("picker-swatches"));scroll->setWidgetResizable(true);scroll->setMaximumHeight(104);auto *palette=new QWidget(scroll);auto *grid=new QGridLayout(palette);scroll->setWidget(palette);dialog->layout()->addWidget(scroll);
    const auto rebuild=[=]{while(auto *item=grid->takeAt(0)){delete item->widget();delete item;}if(!window)return;int index=0;for(const auto &value:window->userSwatches()){auto *button=new QPushButton(palette);button->setFixedSize(24,24);button->setToolTip(value);button->setAccessibleName(value);button->setStyleSheet(s("background:")+value+s(";border:1px solid #777;border-radius:4px;"));grid->addWidget(button,index/4,index%4);++index;QObject::connect(button,&QPushButton::clicked,dialog,[=]{if(dialog)dialog->setCurrentColor(QColor(value));});}};rebuild();
    QObject::connect(add,&QPushButton::clicked,dialog,[=]{if(window&&dialog){window->addUserSwatch(dialog->currentColor());rebuild();}});
    QObject::connect(canvasPick,&QPushButton::clicked,dialog,[=]{if(dialog)static_cast<QDialog *>(dialog.data())->done(2);});
    for(auto *button:dialog->findChildren<QPushButton *>())if(button->text().contains(QStringLiteral("屏幕"))||button->text().contains(s("screen"),Qt::CaseInsensitive)){button->setObjectName(s("picker-screen"));if(screen)QTimer::singleShot(0,button,&QPushButton::click);break;}
    prepareLegacyDialog(*dialog);restoreColorPickerLayout(dialog,initial);
    QColor selected;while(dialog){const int result=dialog->exec();if(!dialog||(parent&&!owner))break;if(result==QDialog::Accepted){selected=dialog->selectedColor();break;}if(result!=2)break;
        const QPointer<CanvasView> view=window?window->canvas():nullptr;if(!view)continue;
        QList<QPointer<QDialog>> hidden;for(auto *widget=parent;widget;widget=widget->parentWidget())if(auto *outer=dynamic_cast<QDialog *>(widget);outer&&outer->isVisible()){hidden.append(outer);outer->hide();}
        QEventLoop loop;QColor picked;QObject::connect(view,&QObject::destroyed,&loop,&QEventLoop::quit);if(parent)QObject::connect(parent,&QObject::destroyed,&loop,&QEventLoop::quit);
        view->beginColorPick([&](QColor color){picked=color;loop.quit();});loop.exec();if(view)view->cancelColorSample();for(const auto &outer:hidden)if(outer)outer->show();if(dialog&&picked.isValid())dialog->setCurrentColor(picked);
    }
    if(dialog)delete dialog.data();if(parent&&!owner)return {};if(!selected.isValid()){if(preview)preview(initial);return {};}
    if(window)window->rememberChosenColor(selected,role);return selected;
}
void MainWindow::rememberChosenColor(QColor color,const QString &role){
    if(!color.isValid())return;if(canvas()&&canvas()->maskTarget&&(role==s("foreground")||role==s("background")))return;lastColor_=color;settings_->setValue(s("colorHistory/last"),color.name());if(role==s("text")){lastTextColor_=color;settings_->setValue(s("colorHistory/text"),color.name());}
}
QStringList MainWindow::userSwatches()const{return settings_->value(s("colors/userSwatches")).toStringList().mid(0,100);}
void MainWindow::addUserSwatch(QColor color){if(!color.isValid())return;auto colors=userSwatches();colors.removeAll(color.name());colors.prepend(color.name());while(colors.size()>100)colors.removeLast();settings_->setValue(s("colors/userSwatches"),colors);rebuildUserSwatches();}
}
