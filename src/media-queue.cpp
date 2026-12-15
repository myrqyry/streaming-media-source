#include "media-queue.hpp"
#include "resolver.hpp"
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QRandomGenerator>
#include <QUrl>
#include <QUrlQuery>
#include <algorithm>
QString videoId(const QString &url) {
  if (!validYoutube(url))
    return {};
  QUrl u(url);
  QString id;
  auto parts = u.path().split('/', Qt::SkipEmptyParts);
  if (u.host() == "youtu.be" && parts.size() == 1)
    id = parts[0];
  else if (u.path() == "/watch")
    id = QUrlQuery(u).queryItemValue("v");
  else if (parts.size() == 2 &&
           (parts[0] == "shorts" || parts[0] == "live" || parts[0] == "embed"))
    id = parts[1];
  static const QRegularExpression re("^[A-Za-z0-9_-]{11}$");
  return re.match(id).hasMatch() ? id : QString{};
}
QString canonicalMediaUrl(const QString &url) {
  if (url.size() > 2048)
    return {};
  auto id = videoId(url);
  if (!id.isEmpty())
    return "https://www.youtube.com/watch?v=" + id;
  return canonicalProviderUrl(url);
}
bool validSourceMediaUrl(const QString &url, bool audioOnly) {
  if (canonicalMediaUrl(url).isEmpty())
    return false;
  auto p = mediaProvider(url);
  return audioOnly ? p == MediaProvider::YouTube || audioOnlyProvider(p)
                   : !audioOnlyProvider(p);
}
QString mediaLabel(const QString &url) {
  auto id = videoId(url);
  if (!id.isEmpty())
    return id;
  return providerLabel(url);
}
bool MediaQueue::append(const QString &url) {
  if (urls.size() >= 100 || canonicalMediaUrl(url.trimmed()).isEmpty())
    return false;
  auto twitch = canonicalProviderUrl(url.trimmed());
  urls.append(twitch.isEmpty() ? url.trimmed() : twitch);
  // Match the persisted JSON limit on every producer, not only on load.
  // Preserve original YouTube URL spelling and reject an overfull append
  // without touching the already admitted entries.
  if (serialize().size() > 100000) {
    urls.removeLast();
    return false;
  }
  return true;
}
bool MediaQueue::move(int from, int to) {
  if (from < 0 || to < 0 || from >= urls.size() || to >= urls.size() ||
      from == to)
    return false;
  urls.move(from, to);
  return true;
}
QString MediaQueue::take(int i) {
  return i < 0 || i >= urls.size() ? QString{} : urls.takeAt(i);
}
MediaQueue MediaQueue::fromJson(const QString &json) {
  MediaQueue q;
  if (json.size() > 100000)
    return q;
  auto d = QJsonDocument::fromJson(json.toUtf8());
  if (!d.isArray())
    return q;
  for (auto v : d.array())
    if (v.isString())
      q.append(v.toString());
  return q;
}
RepeatMode repeatMode(qint64 value) {
  return value == 1 ? RepeatMode::One : value == 2 ? RepeatMode::Queue : RepeatMode::Off;
}
void MediaQueue::shuffle() {
  for (int i = int(urls.size()) - 1; i > 0; --i)
    urls.swapItemsAt(i, QRandomGenerator::global()->bounded(i + 1));
}
QString MediaQueue::naturalNext(const QString &completed, RepeatMode mode, bool autoAdvance) {
  if (mode == RepeatMode::One)
    return completed;
  if (!autoAdvance)
    return {};
  if (mode != RepeatMode::Queue)
    return take(0);
  if (urls.isEmpty())
    return completed;
  // Rotate transactionally, including at the 100-entry limit. Never lose
  // the completed item when the serialized queue cannot retain it.
  auto rotated = *this;
  auto next = rotated.take(0);
  if (!rotated.append(completed) || rotated.serialize().size() > 100000)
    return {};
  *this = std::move(rotated);
  return next;
}
QString MediaQueue::serialize() const {
  return QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(urls))
                               .toJson(QJsonDocument::Compact));
}

qint64 kickClipDuration(qint64 decoder, qint64 reported) {
  // Kick clip HLS can include a small amount of segment padding. Only
  // accept a positive, independently reported clip duration within 3s.
  return decoder > 0 && reported > 0 && reported <= decoder &&
                 decoder - reported <= 3000
             ? reported
             : decoder;
}
bool reachedVodEnd(qint64 position, qint64 duration, bool live) {
  if (live || duration <= 0 || position <= 0)
    return false;
  const auto tolerance = std::clamp<qint64>(duration / 20, 250, 3000);
  return position >= duration - tolerance;
}

QString MediaQueue::appendRequest(const QString &url, const QString &current,
                                  bool enabled) {
  if (!enabled)
    return "disabled";
  auto id = canonicalMediaUrl(url.trimmed());
  if (url.size() > 2048 || id.isEmpty())
    return "invalid_url";
  if (canonicalMediaUrl(current) == id)
    return "duplicate";
  for (const auto &item : urls)
    if (canonicalMediaUrl(item) == id)
      return "duplicate";
  if (urls.size() >= 100)
    return "queue_full";
  return append(id) ? "queued" : "queue_full";
}

void VodProgress::observe(qint64 ms) {
  if (ms < 0)
    return;
  std::lock_guard<std::mutex> lock(mutex);
  if (target >= 0) {
    // Both positions are nonnegative, so their difference cannot overflow.
    if ((ms >= target ? ms - target : target - ms) > 2000)
      return;
    target = -1;
  }
  high = std::max(high, ms);
}
