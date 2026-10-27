#include <QGuiApplication>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QSurfaceFormat>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFile>
#include <cstdio>

int main(int argc,char **argv){QGuiApplication app(argc,argv);QJsonObject result{{QStringLiteral("qt"),QString::fromLatin1(qVersion())},{QStringLiteral("platform"),QGuiApplication::platformName()}};QSurfaceFormat requested;requested.setVersion(3,3);requested.setProfile(QSurfaceFormat::CoreProfile);requested.setRenderableType(QSurfaceFormat::OpenGL);QOpenGLContext context;context.setFormat(requested);const bool created=context.create();QOffscreenSurface surface;surface.setFormat(context.format());surface.create();const bool current=created&&surface.isValid()&&context.makeCurrent(&surface);result[QStringLiteral("contextCreated")]=created;result[QStringLiteral("current")]=current;if(current){auto *f=context.functions();f->initializeOpenGLFunctions();for(const auto &[key,token]:{std::pair{QStringLiteral("vendor"),GL_VENDOR},std::pair{QStringLiteral("renderer"),GL_RENDERER},std::pair{QStringLiteral("version"),GL_VERSION}}){const auto *bytes=f->glGetString(token);result[key]=bytes?QString::fromLatin1(reinterpret_cast<const char *>(bytes)):QString();}GLint maximum=0;f->glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maximum);result[QStringLiteral("maxTextureSize")]=maximum;result[QStringLiteral("desktopOpenGL")]=!context.isOpenGLES();context.doneCurrent();}const auto json=QJsonDocument(result).toJson(QJsonDocument::Indented);std::fwrite(json.constData(),1,size_t(json.size()),stdout);if(argc>1){QFile file(QString::fromLocal8Bit(argv[1]));if(!file.open(QIODevice::WriteOnly))return 3;file.write(json);}return current?0:2;}
