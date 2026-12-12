#pragma once
#include "resolver.hpp"
#include "extractor-proxy.hpp"
#include <QCryptographicHash>
#include <QProcessEnvironment>

// Retain only a short-lived, in-memory snapshot for one active indexed
// session. No URL or route identity is published to settings or logs.
struct IndexedManifest {
  QByteArray normalized, route;
  QString url, title;
  QJsonObject info;
  int height;
  bool audioOnly, allowTs;
  qint64 validatedAt;
};

inline std::optional<QByteArray> indexedSeekRoute(const QProcessEnvironment &env) {
  const auto proxy=playbackProxy(env);
  if(!proxy||!proxy->isEmpty()||!extractorEnvironment(env,env.value(extractorProxyVariable)))
    return {};
  QCryptographicHash hash(QCryptographicHash::Sha256);
  for(const auto *key:{"http_proxy","https_proxy","all_proxy","no_proxy",
                      "HTTP_PROXY","HTTPS_PROXY","ALL_PROXY","NO_PROXY",
                      extractorProxyVariable,playbackProxyVariable}) {
    const auto value=env.value(key).toUtf8();
    hash.addData(QByteArray::number(value.size())+":"+value);
  }
  return hash.result();
}

inline std::shared_ptr<const IndexedManifest> makeIndexedManifest(
    const Media &media,const QByteArray &normalized,const QString &url,int height,
    bool audioOnly,bool allowTs,const QByteArray &route,qint64 now) {
  if(media.live||!media.segmentVod||!media.hlsDirect||!media.error.isEmpty()||
     !media.playbackProxy.isEmpty()||route.isEmpty()||normalized.isEmpty()||
     normalized.size()>4*1024*1024)
    return {};
  return std::make_shared<const IndexedManifest>(IndexedManifest{
    normalized,route,url,media.title,media.info,height,audioOnly,allowTs,now});
}

inline std::optional<Media> reuseIndexedManifest(
    const std::shared_ptr<const IndexedManifest> &cache,const QString &url,int height,
    bool audioOnly,const QByteArray &route,qint64 now,qint64 target,
    const std::function<bool(const QString&)> &probe) {
  constexpr qint64 lifetimeMs=60000;
  if(!cache||cache->url!=url||cache->height!=height||cache->audioOnly!=audioOnly||
     cache->route!=route||now<cache->validatedAt||now-cache->validatedAt>=lifetimeMs)
    return {};
  const auto slice=sliceFinitePlaylist(cache->normalized,target,cache->allowTs);
  if(slice.manifest.isEmpty())return {};
  // Verify the first selected media segment and any initialization map using
  // the existing provider-specific bounded HTTPS probe. Do not resolve again
  // merely to obtain a new manifest; failed probes take the normal path.
  QString map,segment;
  for(const auto &line:slice.manifest.split('\n')){
    if(line.startsWith("#EXT-X-MAP:URI=\"")){
      const auto end=line.indexOf('"',16);
      if(end<16)return {};
      map=QString::fromUtf8(line.mid(16,end-16));
    }else if(!line.isEmpty()&&!line.startsWith('#')){
      segment=QString::fromUtf8(line);break;
    }
  }
  const auto provider=mediaProvider(url);
  if(segment.isEmpty()||!validMediaUrl(segment,provider)||
     (!map.isEmpty()&&(!validMediaUrl(map,provider)||!probe(map)))||!probe(segment))
    return {};
  Media result;
  result.title=cache->title;result.info=cache->info;
  result.manifest=QString::fromUtf8(slice.manifest);
  result.hlsDirect=true;result.segmentVod=true;
  result.segmentStartMs=slice.startMs;result.segmentDurationMs=slice.durationMs;
  result.indexedManifest=cache;result.cachedSeek=true;
  return result;
}
