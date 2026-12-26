#pragma once
#include <QByteArray>
#include <QImage>
#include <QString>
#include <memory>

namespace compositor {
class ColorProfile {
public:
    static std::shared_ptr<ColorProfile> create(const QByteArray &icc);
    ~ColorProfile();
    ColorProfile(const ColorProfile &)=delete;
    ColorProfile &operator=(const ColorProfile &)=delete;
    QString name() const;
    QByteArray digest() const;
    QByteArray toCmyk(QByteArrayView rgb) const;
    QByteArray toRgb(QByteArrayView cmyk) const;
    QImage proof(const QImage &image) const;
    QImage gamutWarning(const QImage &image) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    explicit ColorProfile(const QByteArray &icc);
};
}
