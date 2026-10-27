#pragma once
#include <QDialog>
#include <QImage>
#include <functional>

class QDoubleSpinBox;
class QComboBox;
class QCheckBox;
class QLabel;
class QDialogButtonBox;
namespace compositor {
class GeometryDialog final:public QDialog {
public:
    GeometryDialog(QSize original,double resolution,bool image,QWidget *parent=nullptr);
    QSize targetSize()const;
    double resolution()const;
    bool resampling()const;
    QString method()const;
    QPointF anchor()const;
    void setPreview(QImage image);
    void setBusy(bool busy);
    void complete(bool success,bool cancelled,const QString &error={});
    void showError(const QString &error);
    std::function<void()> apply,cancelWork;
    void accept()override;
    void reject()override;
private:
    QSize original_;
    bool image_,busy_=false,cancelRequested_=false,updating_=false;
    double widthPixels_,heightPixels_;
    QDoubleSpinBox *width_,*height_,*resolution_;
    QComboBox *unit_,*method_,*anchor_,*presets_;
    QCheckBox *linked_,*resample_;
    QLabel *preview_,*message_;
    QWidget *fields_;
    QDialogButtonBox *buttons_;
    QImage previewSource_;
    double unitFactor()const;
    void sync();
    void changeDimension(bool width,double value);
    void updatePreview();
};
}
