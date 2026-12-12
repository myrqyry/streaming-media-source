#pragma once
#include <QStringList>
#include <mutex>
enum class RepeatMode { Off, One, Queue };
RepeatMode repeatMode(qint64 value);
class MediaQueue {
  QStringList urls;

public:
  static MediaQueue fromJson(const QString &json);
  QString serialize() const;
  const QStringList &items() const { return urls; }
  bool append(const QString &url);
  QString appendRequest(const QString &url, const QString &current,
                        bool enabled);
  bool move(int from, int to);
  QString take(int index);
  void shuffle();
  QString naturalNext(const QString &completed, RepeatMode mode, bool autoAdvance);
};
QString videoId(const QString &url);
QString canonicalMediaUrl(const QString &url);
QString mediaLabel(const QString &url);
qint64 kickClipDuration(qint64 decoder, qint64 reported);
bool reachedVodEnd(qint64 position, qint64 duration, bool live);

// A decoder may reset its clock before reporting EOF. Preserve observed
// progress, but require confirmation of an explicit seek before tracking again.
class VodProgress {
  mutable std::mutex mutex;
  qint64 high = 0, target = -1;

public:
  void reset() {
    std::lock_guard<std::mutex> lock(mutex);
    high = 0;
    target = -1;
  }
  void seek(qint64 ms) {
    std::lock_guard<std::mutex> lock(mutex);
    high = 0;
    target = ms < 0 ? 0 : ms;
  }
  void observe(qint64 ms);
  qint64 position() const {
    std::lock_guard<std::mutex> lock(mutex);
    return high;
  }
};

bool validSourceMediaUrl(const QString &url, bool audioOnly);
