#pragma once
#include "runtime/asset-worker.hpp"
#include "playlist-metadata.hpp"
#include <QUrl>
#include <QBuffer>
#include <QImageReader>
#include <QImage>
#include <QString>
namespace media {
inline QImage decodeThumbnail(const QByteArray &bytes, QSize target) {
  if(bytes.isEmpty() || bytes.size()>1024*1024 || !target.isValid() || target.width()>320 || target.height()>180)return {};
  QBuffer buffer;
  buffer.setData(bytes);
  buffer.open(QIODevice::ReadOnly);
  QImageReader reader(&buffer);
  auto format = reader.format().toLower();
  if (format != "jpeg" && format != "png" && format != "webp")
    return {};
  auto size = reader.size();
  if (!size.isValid() || size.width() > 1920 || size.height() > 1920 ||
      qint64(size.width()) * size.height() > 1920 * 1080)
    return {};
  reader.setScaledSize(size.scaled(target, Qt::KeepAspectRatio));
  return reader.read();
}
struct ThumbJob { QString id; QByteArray bytes; QSize target; QString url; };
struct ThumbResult { QString id; QImage image; QString url; };
// Cache keys are YouTube video IDs or canonical provider URLs.
inline QUrl queueThumbnailUrl(const QString &id, const PlaylistMetadata &metadata) {
  return id.startsWith("https://") ? QUrl(metadata.details.value("thumbnail").toString())
                                  : QUrl("https://i.ytimg.com/vi/"+id+"/mqdefault.jpg");
}
struct CachedPlaylistItem {
  PlaylistMetadata metadata;
  QImage image;
  bool titleDone = false, imageDone = false, generated = false;
  void completeThumbnail(ThumbResult &result) {
    const auto expected = queueThumbnailUrl(result.id, metadata);
    if (!generated && !expected.isEmpty() && expected == QUrl(result.url)) {
      imageDone = true;
      if (!result.image.isNull()) image = std::move(result.image);
    }
  }
};
using ThumbWorker=starter::runtime::AssetWorker<ThumbJob,ThumbResult,2>;
inline std::optional<ThumbResult> decodeThumbJob(const ThumbJob &j) {
  try {return ThumbResult{j.id,decodeThumbnail(j.bytes,j.target),j.url};}
  catch (...) {return ThumbResult{j.id,{},j.url};}
}
}
