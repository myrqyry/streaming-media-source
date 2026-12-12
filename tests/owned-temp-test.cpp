#include "owned-media-temp.hpp"
#include <QCoreApplication>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <cstdio>
#include <cstdlib>
#ifdef Q_OS_UNIX
#include <unistd.h>
#include <utime.h>
#include <ctime>
#endif
static void check(bool ok,const char *msg) {
  if(!ok){std::fprintf(stderr,"%s\n",msg);std::exit(1);}
}
static void put(const QString &path) {
  QFile f(path);
  check(f.open(QIODevice::WriteOnly|QIODevice::NewOnly),"create fixture");
  check(f.write("fixture")==7,"write fixture");
}
int main(int argc,char **argv) {
  QCoreApplication app(argc,argv);
#ifdef Q_OS_UNIX
  if(argc==4&&(QByteArray(argv[1])=="crash"||QByteArray(argv[1])=="hold")){
    OwnedMediaTemp dir(QByteArray(argv[3])=="clip"?OwnedMediaTemp::Kind::Clip:OwnedMediaTemp::Kind::Manifest,QString::fromUtf8(argv[2]));
    check(dir.isValid(),"child temp");
    put(dir.filePath(QByteArray(argv[3])=="clip"?"clip.mp4":"1-video.m3u8"));
    std::puts(qPrintable(dir.path()));std::fflush(stdout);
    if(QByteArray(argv[1])=="hold"){std::getchar();return 0;}
    _exit(0); // Real abrupt exit; no destructor or lock release by application.
  }
  QTemporaryDir test;
  check(test.isValid(),"fixture root");
  const auto root=test.filePath("owned");
  QString livePath;
  {
    OwnedMediaTemp live(OwnedMediaTemp::Kind::Manifest,root);
    check(live.isValid(),"active lease");
    livePath=live.path();put(live.filePath("1.m3u8"));
    auto orphan=[&](const char *kind){
      QProcess child;
      child.start(app.applicationFilePath(),{"crash",root,kind});
      check(child.waitForFinished(3000)&&child.exitCode()==0,"crash fixture exited");
      auto path=QString::fromUtf8(child.readAllStandardOutput()).trimmed();
      check(QFileInfo(path).isDir(),"orphan remains");
      return path;
    };
    const auto clip=orphan("clip"), manifest=orphan("manifest"), unknown=orphan("manifest");
    put(QDir(unknown).filePath("unrecognized.txt"));
    const auto linked=orphan("manifest");
    const auto outside=test.filePath("external.txt");put(outside);
    check(QFile::link(outside,QDir(linked).filePath("2.m3u8")),"symlink fixture");
    const auto unowned=QDir(root).filePath("manifest-ABCDEF");
    check(QDir().mkdir(unowned),"unmarked fixture");put(QDir(unowned).filePath("1.m3u8"));
    check(OwnedMediaTemp::sweep(root,3600)==0,"fresh orphan retained");
    auto age=[&](const QString &path){
      const auto old=std::time(nullptr)-3700;
      const struct utimbuf times{old,old};
      check(::utime(QFile::encodeName(path).constData(),&times)==0,"fixture age");
    };
    for(const auto &path:{clip,manifest}){
      age(QDir(path).filePath("lease"));
      age(QDir(path).filePath(path==clip?"clip.mp4":"1-video.m3u8"));
      age(path);
    }
    QProcess other;
    other.start(app.applicationFilePath(),{"hold",root,"manifest"});
    check(other.waitForReadyRead(3000),"second process lease ready");
    const auto held=QString::fromUtf8(other.readAllStandardOutput()).trimmed();
    check(QFileInfo(held).isDir(),"second process directory");
    age(QDir(held).filePath("lease"));age(QDir(held).filePath("1-video.m3u8"));age(held);
    check(OwnedMediaTemp::sweep(root,3600)==2,"only two aged crash orphans removed");
    check(QFileInfo::exists(held),"other process lock preserved");
    other.closeWriteChannel();
    check(other.waitForFinished(3000)&&other.exitCode()==0,"second process exits");
    check(!QFileInfo::exists(held),"second process normal cleanup");
    check(!QFileInfo::exists(clip)&&!QFileInfo::exists(manifest),"orphan directories removed");
    check(QFileInfo::exists(live.filePath("1.m3u8")),"active lease preserved");
    check(QFileInfo::exists(outside)&&QFileInfo::exists(linked)&&QFileInfo::exists(unknown)&&QFileInfo::exists(unowned),"unknown and symlink entries preserved");
    check(OwnedMediaTemp::sweep(root,0)==0,"idempotent cleanup");
  }
  check(!QFileInfo::exists(livePath),"normal destructor cleanup");
#else
  OwnedMediaTemp dir(OwnedMediaTemp::Kind::Manifest);
  check(dir.isValid(),"platform temporary directory");
  put(dir.filePath("1.m3u8"));
#endif
  std::puts("OWNED_MEDIA_TEMP_PASS");
}
