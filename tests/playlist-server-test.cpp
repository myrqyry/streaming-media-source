#include "playlist-server.hpp"
#include <QCoreApplication>
#include <QHostAddress>
#include <QTcpSocket>
#include <QUrl>
#include <cstdlib>
#include <iostream>

static void check(bool condition, const char *message) {
  if (!condition) {
    std::cerr << message << '\n';
    std::exit(1);
  }
}
static QByteArray request(const QUrl &url, const QByteArray &method = "GET") {
  QTcpSocket socket;
  socket.connectToHost(QHostAddress::LocalHost, quint16(url.port()));
  check(socket.waitForConnected(2000), "connect to loopback");
  const auto path = url.path().toUtf8();
  socket.write(method + " " + path + " HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
  socket.waitForBytesWritten(2000);
  QByteArray response;
  while (socket.state() != QAbstractSocket::UnconnectedState) {
    if (!socket.bytesAvailable() && !socket.waitForReadyRead(2000))
      break;
    response += socket.readAll();
  }
  return response + socket.readAll();
}
int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  PlaylistServer server;
  check(server.ready(), "loopback server starts");
  auto entry = server.publish("#EXTM3U\nvideo.m3u8\n", "#EXTM3U\nVIDEO\n",
                              "#EXTM3U\nAUDIO\n");
  check(bool(entry), "publish bounded bundle");
  QUrl master(entry->url);
  check(master.host() == "127.0.0.1" && master.port() > 0, "loopback only");
  auto video = master.resolved(QUrl("video.m3u8"));
  auto audio = master.resolved(QUrl("audio.m3u8"));
  check(request(master).endsWith("#EXTM3U\nvideo.m3u8\n"), "master bytes");
  check(request(video).endsWith("#EXTM3U\nVIDEO\n"), "video bytes");
  check(request(audio).endsWith("#EXTM3U\nAUDIO\n"), "audio bytes");
  check(request(master, "POST").startsWith("HTTP/1.1 405"), "reject writes");
  check(request(master.resolved(QUrl("other.m3u8"))).startsWith("HTTP/1.1 404"),
        "no arbitrary path");
  auto unknown = master;
  unknown.setPath("/unknown/master.m3u8");
  check(request(unknown).startsWith("HTTP/1.1 404"), "unknown token");
  check(!server.publish(QByteArray(1048577, 'x'), {}, {}),
        "reject oversize manifest");
  entry.reset();
  check(request(master).startsWith("HTTP/1.1 404"), "lease revokes all paths");
  auto second = server.publish("#EXTM3U\n", {}, {});
  check(second && second->url != master.toString(),
        "new generation has new token");
}
