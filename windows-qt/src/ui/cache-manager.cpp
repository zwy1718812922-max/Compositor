#include "studio-language.h"
#include "main-window.h"
#include "raster/pixel-budget.h"
#include "persistence/project-store.h"
#include "dialog-layout.h"
#include "render/compositor.h"
#include "render/gpu-compositor.h"
#include <QDialog>
#include <QDir>
#include <QGroupBox>
#include <QGridLayout>
#include <QProgressBar>
#include <QPushButton>
#include <QTabWidget>
#include <QVBoxLayout>

namespace compositor {
namespace {
QString amount(qint64 bytes){
    if(bytes>0&&bytes<1024*1024)return QStringLiteral("%1 KiB").arg((bytes+1023)/1024);
    return QStringLiteral("%1 MiB").arg(bytes/1048576.,0,'f',1);
}
struct Meter {
    QLabel *value;
    QProgressBar *bar;
    QPushButton *button;
    qint64 budget;
    void update(qint64 used)const{
        value->setText(QStringLiteral("%1 / %2").arg(amount(used),amount(budget)));
        bar->setValue(int(std::min<qint64>(1000,used*1000/budget)));
    }
};
}

void MainWindow::cacheManager(){
    const auto name=QStringLiteral("cache-manager");
    if(auto *open=findChild<QDialog *>(name)){
        open->showNormal();open->raise();open->activateWindow();return;
    }
    auto *dialog=new QDialog(this);
    dialog->setObjectName(name);dialog->setWindowTitle(QStringLiteral("内存、显存与磁盘缓存"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);dialog->setMinimumWidth(450);
    auto *layout=new QVBoxLayout(dialog);layout->setContentsMargins(18,16,18,16);layout->setSpacing(12);
    layout->addWidget(new QLabel(QStringLiteral("所有打开的工程  ·  编辑器缓存用量 / 预算"),dialog));
    const auto meter=[&](QString title,QString key,QString action,QString hint,qint64 budget){
        auto *box=new QGroupBox(title,dialog);auto *grid=new QGridLayout(box);
        auto *value=new QLabel(box);value->setObjectName(key+QStringLiteral("-usage"));
        auto *button=new QPushButton(action,box);button->setObjectName(key+QStringLiteral("-clear"));
        button->setAutoDefault(false);
        auto *bar=new QProgressBar(box);bar->setRange(0,1000);bar->setTextVisible(false);bar->setFixedHeight(7);
        auto *note=new QLabel(hint,box);note->setWordWrap(true);
        grid->addWidget(value,0,0);grid->addWidget(button,0,1);grid->addWidget(bar,1,0,1,2);
        grid->addWidget(note,2,0,1,2);grid->setColumnStretch(0,1);layout->addWidget(box);
        return Meter{value,bar,button,budget};
    };
    const auto memory=meter(QStringLiteral("内存 · 像素分页"),QStringLiteral("memory"),QStringLiteral("释放内存"),
        QStringLiteral("将驻留像素转存到临时磁盘，并释放效果缓存。再次访问时可能需要重新读取。"),pixelPageBudget());
    const auto gpu=meter(QStringLiteral("显存 · OpenGL 合成"),QStringLiteral("gpu"),QStringLiteral("释放显存"),
        QStringLiteral("统计合成器的纹理和帧缓冲。CPU 绘制时可能为零。需要时自动重建。"),GpuCompositor::CacheBudget);
    const auto disk=meter(QStringLiteral("磁盘 · 临时分页"),QStringLiteral("disk"),QStringLiteral("清理闲置缓存"),
        QStringLiteral("回收闲置效果和无引用的临时页。正在使用的像素、撤销记录和恢复副本会保留。"),PagePool::DiskBudget);
    auto *purge=new QPushButton(QStringLiteral("清除首屏和解码缓存（256 + 512 MiB）"),dialog);
    purge->setObjectName(QStringLiteral("purge-viewports"));layout->addWidget(purge);
    auto *status=new QLabel(QStringLiteral("每秒刷新，仅统计应用管理的缓存。"),dialog);
    status->setWordWrap(true);status->setObjectName(QStringLiteral("cache-status"));layout->addWidget(status);
    connect(purge,&QPushButton::clicked,dialog,[this,status]{
        QDir root(studioPath(QStringLiteral("viewports")));
        qint64 bytes=0;
        for(const auto &entry:root.entryInfoList({QStringLiteral("*.png"),QStringLiteral("*.rgba")},QDir::Files|QDir::NoSymLinks)){
            const auto size=entry.size();
            if(entry.completeBaseName().size()==64&&QFile::remove(entry.absoluteFilePath()))bytes+=size;
        }
        status->setText(studioLabel(status,QStringLiteral("已清除 %1 首屏和解码缓存。")).arg(amount(bytes)));
    });
    auto *closeButton=new QPushButton(QStringLiteral("关闭"),dialog);
    connect(closeButton,&QPushButton::clicked,dialog,&QDialog::close);layout->addWidget(closeButton,0,Qt::AlignRight);
    auto *saveUsage=new QLabel(dialog);layout->addWidget(saveUsage);
    const auto refresh=[memory,gpu,disk,saveUsage]{
        saveUsage->setText(studioLabel(saveUsage,QStringLiteral("保存用压缩图层缓存  %1 / 64 MiB")).arg(ProjectStore::saveCacheBytes()/1048576.,0,'f',1));
        const auto stats=PagePool::cachedStats();
        memory.update(stats.resident);disk.update(stats.disk);
        const auto bytes=GpuCompositor::allocatedBytes();gpu.update(bytes);gpu.button->setEnabled(bytes>0);
    };
    auto *timer=new QTimer(dialog);connect(timer,&QTimer::timeout,dialog,refresh);timer->start(1000);
    connect(gpu.button,&QPushButton::clicked,dialog,[this,status,refresh]{
        bool ok=true;
        for(int i=0;i<tabs_->count();++i)
            if(auto *view=dynamic_cast<CanvasView *>(tabs_->widget(i)))ok&=view->releaseGpuCache();
        refresh();status->setText(ok?QStringLiteral("已释放合成器缓存。"):QStringLiteral("部分画布的图形上下文不可用。"));
    });
    const auto reclaim=[this,memory,disk,status,refresh,guard=QPointer<QDialog>(dialog)](bool spill){
        const auto before=PagePool::cachedStats();
        memory.button->setEnabled(false);disk.button->setEnabled(false);
        status->setText(QStringLiteral("正在后台整理缓存…"));
        try{
            jobs_.submit(QStringLiteral("workspace"),QStringLiteral("整理缓存"),8LL*1024*1024,
                [pool=pool_,spill](const Scheduler::Cancellation &cancel)->QVariant{
                    clearEffectCache();
                    if(spill)ProjectStore::clearSaveCache();
                    if(spill)pool->trimShared([cancel]{return cancel->load();});
                    PagePool::globalStats();return true;
                },[guard,memory,disk,status,refresh,before,spill](const Scheduler::Result &result){
                    if(!guard)return;
                    memory.button->setEnabled(true);disk.button->setEnabled(true);refresh();
                    if(result.cancelled){status->setText(QStringLiteral("清理已取消。"));return;}
                    if(!result.error.isEmpty()){status->setText(result.error);return;}
                    const auto after=PagePool::cachedStats();
                    const auto saved=spill?before.resident-after.resident:before.disk-after.disk;
                    status->setText(saved>0?studioLabel(status,QStringLiteral("已释放 %1 %2。")).arg(amount(saved),spill?QStringLiteral("内存"):QStringLiteral("磁盘空间")):
                        QStringLiteral("整理完成，当前没有可释放的空间。"));
                },Scheduler::Priority::Background);
        }catch(const std::exception &error){
            memory.button->setEnabled(true);disk.button->setEnabled(true);status->setText(QString::fromUtf8(error.what()));
        }
    };
    connect(memory.button,&QPushButton::clicked,dialog,[reclaim]{reclaim(true);});
    connect(disk.button,&QPushButton::clicked,dialog,[reclaim]{reclaim(false);});
    refresh();prepareLegacyDialog(*dialog);dialog->show();
}
}
