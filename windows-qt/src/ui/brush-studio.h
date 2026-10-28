#pragma once
#include "raster/brush-profile.h"
#include <QDialog>
namespace compositor {
class BrushStudio:public QDialog {
public:
    BrushStudio(BrushProfile profile,QWidget *parent=nullptr);
    BrushProfile resultProfile()const;
    bool saveCopy()const{return copy_;}
private:
    BrushProfile profile_;
    bool copy_=false;
};
}
