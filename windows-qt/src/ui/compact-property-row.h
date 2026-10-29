#pragma once
#include <QHBoxLayout>
#include <QLabel>
#include <QResizeEvent>
#include <QWidget>
#include <algorithm>

namespace compositor {
// Keep paired controls together, stacking whole cells when the panel is narrow.
class CompactPropertyLayout final:public QLayout {
    QList<QLayoutItem *> items_;
    int minimumWidth(int index) const{return items_[index]->minimumSize().width();}
public:
    explicit CompactPropertyLayout(QWidget *parent):QLayout(parent){setContentsMargins(0,0,0,0);setSpacing(10);}
    ~CompactPropertyLayout(){while(auto *item=takeAt(0))delete item;}
    void addItem(QLayoutItem *item) override{items_.append(item);}
    int count() const override{return items_.size();}
    QLayoutItem *itemAt(int index) const override{return items_.value(index);}
    QLayoutItem *takeAt(int index) override{return index>=0&&index<count()?items_.takeAt(index):nullptr;}
    bool hasHeightForWidth() const override{return true;}
    bool stacked(int width) const{return count()==2&&width<minimumWidth(0)+minimumWidth(1)+spacing();}
    int heightForWidth(int width) const override{
        int height=0;for(auto *item:items_)height=stacked(width)?height+item->sizeHint().height():std::max(height,item->sizeHint().height());
        return height+(stacked(width)?5:0);
    }
    QSize minimumSize() const override{int width=0;for(auto *item:items_)width=std::max(width,item->minimumSize().width());return {width,heightForWidth(10000)};}
    QSize sizeHint() const override{int width=0;for(auto *item:items_)width+=item->sizeHint().width();if(count()>1)width+=spacing();return {width,heightForWidth(width)};}
    void setGeometry(const QRect &rect) override{
        QLayout::setGeometry(rect);if(!count())return;
        if(stacked(rect.width())){int y=rect.y();for(auto *item:items_){const int height=item->sizeHint().height();item->setGeometry({rect.x(),y,rect.width(),height});y+=height+5;}return;}
        const int first=count()==2?std::clamp((rect.width()-spacing())/2,minimumWidth(0),rect.width()-spacing()-minimumWidth(1)):rect.width();
        items_[0]->setGeometry({rect.x(),rect.y(),first,items_[0]->sizeHint().height()});
        if(count()==2)items_[1]->setGeometry({rect.x()+first+spacing(),rect.y(),rect.width()-first-spacing(),items_[1]->sizeHint().height()});
    }
};
class CompactPropertyRow final:public QWidget {
protected:
    void resizeEvent(QResizeEvent *event) override{
        QWidget::resizeEvent(event);const int height=layout()->heightForWidth(event->size().width());
        if(minimumHeight()!=height||maximumHeight()!=height)setFixedHeight(height);
    }
public:
    CompactPropertyRow(const QString &firstLabel,QWidget *first,const QString &secondLabel,QWidget *second,QWidget *parent=nullptr):QWidget(parent){
        auto *row=new CompactPropertyLayout(this);
        for(const auto &entry:{qMakePair(firstLabel,first),qMakePair(secondLabel,second)}){
            if(!entry.second)continue;auto *cell=new QWidget(this);auto *line=new QHBoxLayout(cell);line->setContentsMargins(0,0,0,0);line->setSpacing(5);
            auto *label=new QLabel(entry.first,cell);label->setBuddy(entry.second);line->addWidget(label);line->addWidget(entry.second,1);row->addWidget(cell);
        }
        QSizePolicy policy(QSizePolicy::Expanding,QSizePolicy::Preferred);policy.setHeightForWidth(true);setSizePolicy(policy);
    }
};
}
