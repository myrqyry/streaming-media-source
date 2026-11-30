#pragma once
// Mingcute Icons (Apache-2.0), pinned upstream revision ca98bb55513a22ff0dab713aaf7870b512944653
// Embedded SVGs are intentionally independent of Colorway and require no runtime files.
#include <QHash>
#include <QPixmap>
#include <QPainter>
#include <QSvgRenderer>
#include <QPixmapCache>
namespace streaming_media_dockicons {
inline QPixmap mingcute(const QString &id,const QColor &ink,int side,qreal dpr=1){
 static const QHash<QString,QByteArray> svg={
  {"icon-media-play",R"MC(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><path fill="none" stroke="currentColor" stroke-width="2" d="M6.661 4.88a.47.47 0 0 1 .656-.378c1.032.441 3.375 1.502 6.354 3.222s5.071 3.22 5.97 3.893a.468.468 0 0 1 0 .755c-.889.667-2.954 2.148-5.97 3.89-3.019 1.742-5.334 2.79-6.356 3.226a.468.468 0 0 1-.653-.378c-.135-1.11-.389-3.662-.389-7.116 0-3.452.254-6.003.388-7.115Z"/></svg>)MC"}, // colorway vendored play.svg
  {"icon-media-pause",R"MC(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><path fill="none" stroke="currentColor" stroke-linecap="round" stroke-width="2" d="M8 5v14m8-14v14"/></svg>)MC"}, // colorway vendored pause.svg
  {"icon-media-stop",R"MC(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><path fill="none" stroke="currentColor" stroke-width="2" d="M5 6a1 1 0 0 1 1-1h12a1 1 0 0 1 1 1v12a1 1 0 0 1-1 1H6a1 1 0 0 1-1-1z"/></svg>)MC"}, // colorway vendored stop.svg
  {"icon-media-next",R"MC(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><path fill="none" stroke="currentColor" stroke-linecap="round" stroke-linejoin="round" stroke-width="2" d="M19 6v12M5.228 11.997c0 3.118.248 5.354.35 6.136.02.159.18.251.327.19.723-.301 2.761-1.195 5.487-2.769 2.592-1.496 4.34-2.762 5.041-3.29a.33.33 0 0 0 0-.531c-.709-.534-2.481-1.816-5.04-3.294-2.689-1.552-4.756-2.46-5.487-2.766a.237.237 0 0 0-.329.19c-.101.783-.35 3.018-.35 6.134"/></svg>)MC"}, // colorway vendored skip-forward.svg
  {"icon-media-restart",R"MC(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><path fill="none" stroke="currentColor" stroke-linecap="round" stroke-linejoin="round" stroke-width="2" d="m19.96 10.41-1.708-.382c-.107-.024-.169.12-.077.181l2.673 1.801a.098.098 0 0 0 .154-.081A9.003 9.003 0 0 0 3.307 9.67 9 9 0 0 0 19.487 17"/></svg>)MC"}, // colorway vendored refresh-1.svg
  {"icon-up",R"MC(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><path fill="none" stroke="currentColor" stroke-linecap="round" stroke-linejoin="round" stroke-width="2" d="M6.343 14.657 12 9l5.657 5.657"/></svg>)MC"}, // colorway vendored up.svg
  {"icon-down",R"MC(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><path fill="none" stroke="currentColor" stroke-linecap="round" stroke-linejoin="round" stroke-width="2" d="M17.657 9.343 12 15 6.343 9.343"/></svg>)MC"}, // colorway vendored down.svg
  {"icon-trash",R"MC(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><path fill="none" stroke="currentColor" stroke-linecap="round" stroke-width="2" d="M10 3h4M4 6h16m-1.929 0-1.005 14.071a1 1 0 0 1-.997.929H7.93a1 1 0 0 1-.997-.929L5.929 6"/></svg>)MC"}, // colorway vendored delete.svg
  {"icon-close",R"MC(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><path fill="none" stroke="currentColor" stroke-linecap="round" stroke-width="2" d="m5.636 5.637 12.728 12.728m-12.728 0L18.364 5.637"/></svg>)MC"}, // colorway vendored close.svg
  {"icon-gear",R"MC(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><path fill="none" stroke="currentColor" stroke-linejoin="round" stroke-width="2" d="M17.947 5.545a.51.51 0 0 0-.171-.447 9 9 0 0 0-2.684-1.551.51.51 0 0 0-.473.075c-.761.548-1.658.88-2.619.88-.96 0-1.858-.332-2.62-.88a.51.51 0 0 0-.473-.075 9 9 0 0 0-2.683 1.552.51.51 0 0 0-.171.446c.093.933-.068 1.875-.548 2.706-.48.832-1.215 1.443-2.07 1.828a.51.51 0 0 0-.302.373 9 9 0 0 0 0 3.098.51.51 0 0 0 .301.373c.856.386 1.59.997 2.07 1.828s.642 1.773.549 2.706a.51.51 0 0 0 .171.447 9 9 0 0 0 2.683 1.552c.16.058.336.024.474-.075.761-.549 1.659-.88 2.619-.88s1.858.331 2.62.88a.51.51 0 0 0 .473.075 9 9 0 0 0 2.683-1.552.51.51 0 0 0 .171-.447c-.093-.933.068-1.875.548-2.706s1.215-1.442 2.07-1.828a.51.51 0 0 0 .302-.373 9 9 0 0 0 0-3.098.51.51 0 0 0-.301-.373c-.856-.385-1.59-.996-2.07-1.828-.48-.83-.642-1.773-.549-2.706Z"/><path fill="none" stroke="currentColor" stroke-linejoin="round" stroke-width="2" d="M15 12a3 3 0 1 1-6 0 3 3 0 0 1 6 0Z"/></svg>)MC"}, // colorway vendored settings-3.svg
  {"icon-plus",R"MC(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><path fill="none" stroke="currentColor" stroke-linecap="round" stroke-width="2" d="M5 12h14m-7 7V5"/></svg>)MC"}, // colorway vendored add.svg
 };
 const auto key=QStringLiteral("obs-streaming-media-mingcute:%1:%2:%3:%4").arg(id,ink.name(QColor::HexArgb)).arg(side).arg(dpr);
 QPixmap pix;if(QPixmapCache::find(key,&pix))return pix;
 auto bytes=svg.value(id);if(bytes.isEmpty()||side<=0)return {};
 bytes.replace("currentColor",ink.name().toUtf8());
 QSvgRenderer renderer(bytes);if(!renderer.isValid())return {};
 pix=QPixmap(qMax(1,qRound(side*dpr)),qMax(1,qRound(side*dpr)));
 pix.setDevicePixelRatio(dpr);pix.fill(Qt::transparent);
 {QPainter p(&pix);renderer.render(&p);p.setCompositionMode(QPainter::CompositionMode_SourceIn);p.fillRect(QRectF(0,0,side,side),ink);}
 QPixmapCache::insert(key,pix);return pix;
}
}
