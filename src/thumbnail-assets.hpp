#pragma once
#include "runtime/asset-worker.hpp"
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
using ThumbWorker=starter::runtime::AssetWorker<ThumbJob,ThumbResult,2>;
inline std::optional<ThumbResult> decodeThumbJob(const ThumbJob &j) {
  try {return ThumbResult{j.id,decodeThumbnail(j.bytes,j.target),j.url};}
  catch (...) {return ThumbResult{j.id,{},j.url};}
}
}
