#pragma once
#include "raster/brush-profile.h"
#include "pressure-devices.h"
#include <QDialog>
namespace compositor {
class BrushStudio:public QDialog {
public:
    BrushStudio(BrushProfile profile,QWidget *parent=nullptr,PressureDevices devices={});
    PressureDevices resultDevices()const{return devices_;}
    BrushProfile resultProfile()const;
    bool saveCopy()const{return copy_;}
private:
    BrushProfile profile_;
    PressureDevices devices_;
    bool copy_=false;
};
}
