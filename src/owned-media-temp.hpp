#pragma once
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <memory>
#ifdef Q_OS_UNIX
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

// Private, versioned temporary storage. Only directories created by this
// implementation participate in startup cleanup; legacy paths are untouched.
class OwnedMediaTemp {
public:
  enum class Kind { Manifest, Clip };
private:
  std::unique_ptr<QTemporaryDir> dir;
#ifdef Q_OS_UNIX
  int lease = -1;
  static constexpr const char *magic = "streaming-media-temp-v1\n";
  static bool privateDir(const QString &path) {
    struct stat st{};
    return ::lstat(QFile::encodeName(path).constData(), &st)==0 &&
           S_ISDIR(st.st_mode) && st.st_uid==::geteuid() &&
           (st.st_mode & 0077)==0;
  }
  static bool secureRoot(const QString &root, bool create) {
    if (create) ::mkdir(QFile::encodeName(root).constData(),0700);
    return privateDir(root);
  }
  static int lockFile(const QString &path, bool create) {
    const auto native=QFile::encodeName(path);
    struct stat before{};
    if(!create&&(::lstat(native.constData(),&before)!=0||!S_ISREG(before.st_mode)))
      return -1;
    int fd=::open(native.constData(),
                  O_RDWR|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK|(create?(O_CREAT|O_EXCL):0),0600);
    if(fd<0)return -1;
    struct stat st{};
    if(::fstat(fd,&st)!=0||!S_ISREG(st.st_mode)||st.st_uid!=::geteuid()||
       st.st_nlink!=1||(st.st_mode&0077)!=0||::flock(fd,LOCK_EX|LOCK_NB)!=0){
      ::close(fd);return -1;
    }
    const QByteArray marker(magic);
    if(create){
      if(::write(fd,marker.constData(),marker.size())!=marker.size()){
        ::close(fd);return -1;
      }
    }else{
      char bytes[64];
      const auto size=::read(fd,bytes,sizeof(bytes));
      if(size!=marker.size()||QByteArray(bytes,int(size))!=marker){
        ::close(fd);return -1;
      }
    }
    return fd;
  }
#endif
public:
  static QString rootPath() {
#ifdef Q_OS_UNIX
    return QDir::tempPath()+"/obs-streaming-media-owned-v1-"+QString::number(::geteuid());
#else
    return {};
#endif
  }
  explicit OwnedMediaTemp(Kind kind, const QString &root=rootPath()) {
#ifdef Q_OS_UNIX
    if(secureRoot(root,true)){
      dir=std::make_unique<QTemporaryDir>(QDir(root).filePath(
          kind==Kind::Clip?"clip-XXXXXX":"manifest-XXXXXX"));
      if(dir->isValid()&&privateDir(dir->path()))
        lease=lockFile(dir->filePath("lease"),true);
      if(lease>=0)return;
      dir.reset();
    }
#else
    (void)root;
#endif
    // Preserve normal playback when a managed private root is unavailable.
    // These fallback directories are deliberately never swept.
    dir=std::make_unique<QTemporaryDir>(QDir::tempPath()+
        (kind==Kind::Clip?"/obs-tiktok-XXXXXX":"/obs-streaming-media-XXXXXX"));
  }
  ~OwnedMediaTemp(){
    dir.reset(); // Hold the lease through ordinary directory destruction.
#ifdef Q_OS_UNIX
    if(lease>=0)::close(lease);
#endif
  }
  OwnedMediaTemp(const OwnedMediaTemp&)=delete;
  OwnedMediaTemp&operator=(const OwnedMediaTemp&)=delete;
  bool isValid()const{return dir&&dir->isValid();}
  QString path()const{return dir->path();}
  QString filePath(const QString &name)const{return dir->filePath(name);}

  static int sweep(const QString &root=rootPath(), qint64 minAgeSeconds=3600) {
#ifdef Q_OS_UNIX
    if(minAgeSeconds<0||!secureRoot(root,false))return 0;
    const QRegularExpression name("^(manifest|clip)-[A-Za-z0-9]{6}$");
    const QRegularExpression manifest("^[0-9]+(?:-video|-audio)?\\.m3u8$");
    const auto now=QDateTime::currentDateTimeUtc();
    QDirIterator entries(root,QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks);
    int scanned=0,removed=0;
    while(scanned<64&&entries.hasNext()){
      const auto path=entries.next();++scanned;
      const auto info=entries.fileInfo();
      const auto match=name.match(info.fileName());
      if(!match.hasMatch()||!privateDir(path)||info.lastModified().secsTo(now)<minAgeSeconds)continue;
      const QDir candidate(path);
      const auto marker=candidate.filePath("lease");
      const int fd=lockFile(marker,false);
      if(fd<0)continue;
      // Inspect the complete bounded set before deleting anything. Never
      // recurse, follow symlinks, or remove an unrecognized file.
      QStringList files;
      bool valid=true;
      QDirIterator children(path,QDir::AllEntries|QDir::Hidden|QDir::System|QDir::NoDotAndDotDot);
      while(children.hasNext()){
        const auto file=children.next();
        const auto child=children.fileInfo();
        const auto base=child.fileName();
        struct stat st{};
        if(files.size()>=256||::lstat(QFile::encodeName(file).constData(),&st)!=0||
           !S_ISREG(st.st_mode)||st.st_uid!=::geteuid()||st.st_nlink!=1||
           child.lastModified().secsTo(now)<minAgeSeconds||
           (base!="lease"&&(match.captured(1)=="clip"?base!="clip.mp4":!manifest.match(base).hasMatch()))){
          valid=false;break;
        }
        if(base!="lease")files.append(file);
      }
      if(valid&&QFileInfo::exists(marker)){
        for(const auto &file:files)if(!QFile::remove(file)){valid=false;break;}
        if(valid&&QFile::remove(marker)&&QDir(root).rmdir(info.fileName()))++removed;
      }
      ::close(fd);
    }
    return removed;
#else
    (void)root;(void)minAgeSeconds;return 0;
#endif
  }
};
