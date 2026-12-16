#pragma once
#include "domain/document.h"
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <memory>

namespace compositor {
// GL objects belong to the creating context. Calls and destruction require it
// to be current; unsupported documents use the same CPU renderer as exports.
class GpuCompositor {
public:
    GpuCompositor();
    ~GpuCompositor();
    GpuCompositor(const GpuCompositor &)=delete;
    GpuCompositor &operator=(const GpuCompositor &)=delete;
    static bool supports(const Snapshot &snapshot,double scale=1);
    const QOpenGLFramebufferObject &compose(const Snapshot &snapshot,QRectF region,double scale=1);
    QImage readback()const;
    void present(QRectF target,QSize viewport,GLuint destinationFramebuffer);
    void clear();
    struct Stats {qint64 sourceBytes=0,frameBytes=0;int textures=0;quint64 uploads=0;};
    Stats stats()const;
    static qint64 allocatedBytes();
    static constexpr qint64 CacheBudget=128LL*1024*1024;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
