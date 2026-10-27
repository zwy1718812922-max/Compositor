#include "domain/document.h"
#include "persistence/recovery-store.h"
#include <QCoreApplication>
#include <QFile>
#include <cstdlib>
#include <cstdio>

int main(int argc,char *argv[]){QCoreApplication application(argc,argv);try{if(application.arguments().size()!=2)return 2;auto pool=std::make_shared<compositor::PagePool>();compositor::RecoveryStore store(application.arguments()[1]);compositor::Document document(compositor::blankDocument({32,32},pool),true);
    document.edit(QStringLiteral("red"),[](compositor::Snapshot &snapshot){snapshot.layers[0].pixels.setPixel(1,1,Qt::red);});store.checkpoint(document.id(),document.snapshot(),store.epoch(document.id()));
    document.edit(QStringLiteral("blue"),[](compositor::Snapshot &snapshot){snapshot.layers[0].pixels.setPixel(1,1,Qt::blue);});store.checkpoint(document.id(),document.snapshot(),store.epoch(document.id()));
    // Simulate process loss: session locks are not gracefully released.
    std::_Exit(23);
    }catch(const std::exception &error){std::fprintf(stderr,"%s\n",error.what());return 99;}
}
