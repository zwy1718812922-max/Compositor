#include "platform/ai-process.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QDir>
#include <QTextStream>
#include <QElapsedTimer>
int main(int argc,char **argv){QCoreApplication app(argc,argv);const auto args=app.arguments();if(args.size()!=6)return 2;try{QFile input(args[3]);if(!input.open(QIODevice::ReadOnly))return 3;const auto job=QJsonDocument::fromJson(input.readAll()).object();bool cancel=false;QElapsedTimer elapsed;elapsed.start();const int after=job.value(QStringLiteral("fixtureCancelAfterMs")).toInt(-1),atProgress=job.value(QStringLiteral("fixtureCancelProgress")).toInt(-1);const auto result=compositor::runAi({args[1],args[2],args[5]},job,[&]{return cancel||(after>=0&&elapsed.elapsed()>=after);},[&](QJsonObject progress){QTextStream(stdout)<<QJsonDocument(progress).toJson(QJsonDocument::Compact)<<Qt::endl;if(atProgress>=0&&progress.value(QStringLiteral("progress")).toInt(-1)>=atProgress)cancel=true;});QFile output(args[4]);if(!output.open(QIODevice::WriteOnly))return 4;output.write(QJsonDocument(result).toJson(QJsonDocument::Indented));return 0;}catch(const std::exception &e){QTextStream(stderr)<<e.what()<<Qt::endl;return 1;}}
