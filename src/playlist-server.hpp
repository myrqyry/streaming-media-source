#pragma once
#include <QHash>
#include <QHostAddress>
#include <QNetworkProxy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QTimer>
#include <QUuid>
#include <condition_variable>
#include <memory>
#include <mutex>

// Immutable in-memory manifests only; never fetches media or exposes files.
struct PlaylistLease {
  QString url;
  QByteArray master, video, audio;
};

class PlaylistServer final : private QThread {
  std::mutex mutex;
  std::condition_variable started;
  bool initialized = false;
  quint16 port = 0;
  QHash<QByteArray, std::weak_ptr<const PlaylistLease>> entries;

  QByteArray lookup(const QByteArray &path) {
    const auto parts = path.split('/');
    if (parts.size() != 3 || !parts[0].isEmpty())
      return {};
    std::shared_ptr<const PlaylistLease> entry;
    {
      std::lock_guard<std::mutex> lock(mutex);
      entry = entries.value(parts[1]).lock();
    }
    if (!entry)
      return {};
    if (parts[2] == "master.m3u8")
      return entry->master;
    if (parts[2] == "video.m3u8")
      return entry->video;
    if (parts[2] == "audio.m3u8")
      return entry->audio;
    return {};
  }

  void run() override {
    QTcpServer listener;
    listener.setProxy(QNetworkProxy::NoProxy);
    listener.setMaxPendingConnections(16);
    const bool listening = listener.listen(QHostAddress::LocalHost, 0);
    {
      std::lock_guard<std::mutex> lock(mutex);
      port = listening ? listener.serverPort() : 0;
      initialized = true;
    }
    started.notify_one();
    if (!listening)
      return;
    int connections = 0;
    QObject::connect(&listener, &QTcpServer::newConnection, &listener, [&] {
      while (auto *socket = listener.nextPendingConnection()) {
        if (connections >= 16) {
          socket->abort();
          socket->deleteLater();
          continue;
        }
        ++connections;
        socket->setReadBufferSize(8193);
        QObject::connect(socket, &QObject::destroyed, &listener,
                         [&] { --connections; });
        QObject::connect(socket, &QTcpSocket::disconnected, socket,
                         &QObject::deleteLater);
        QTimer::singleShot(3000, socket, [socket] {
          socket->abort();
          socket->deleteLater();
        });
        auto read = [this, socket, buffer = std::make_shared<QByteArray>()] {
          auto &header = *buffer;
          header += socket->readAll();
          if (header.size() > 8192) {
            socket->abort();
            return;
          }
          if (!header.contains("\r\n\r\n"))
            return;
          if (socket->property("answered").toBool())
            return;
          socket->setProperty("answered", true);
          const auto line = header.left(header.indexOf("\r\n")).split(' ');
          QByteArray body;
          QByteArray status = "400 Bad Request";
          if (line.size() == 3 &&
              (line[2] == "HTTP/1.0" || line[2] == "HTTP/1.1")) {
            if (line[0] != "GET")
              status = "405 Method Not Allowed";
            else {
              body = lookup(line[1]);
              status = body.isEmpty() ? "404 Not Found" : "200 OK";
            }
          }
          socket->write("HTTP/1.1 " + status +
                        "\r\nContent-Type: application/vnd.apple.mpegurl"
                        "\r\nCache-Control: no-store\r\nConnection: close"
                        "\r\nContent-Length: " +
                        QByteArray::number(body.size()) + "\r\n\r\n" + body);
          socket->disconnectFromHost();
        };
        QObject::connect(socket, &QTcpSocket::readyRead, socket, read);
        if (socket->bytesAvailable())
          read();
      }
    });
    exec();
    // Destroy clients before local captured state leaves scope.
    for (auto *socket : listener.findChildren<QTcpSocket *>())
      delete socket;
  }

public:
  PlaylistServer() {
    start();
    std::unique_lock<std::mutex> lock(mutex);
    started.wait(lock, [&] { return initialized; });
  }
  ~PlaylistServer() override {
    quit();
    wait();
  }
  bool ready() const { return port != 0; }
  std::shared_ptr<const PlaylistLease>
  publish(QByteArray master, QByteArray video, QByteArray audio) {
    constexpr qsizetype limit = 1048576;
    if (!ready() || !master.startsWith("#EXTM3U") || master.size() > limit ||
        video.size() > limit || audio.size() > limit)
      return {};
    std::lock_guard<std::mutex> lock(mutex);
    for (auto it = entries.begin(); it != entries.end();) {
      if (it.value().expired())
        it = entries.erase(it);
      else
        ++it;
    }
    if (entries.size() >= 128)
      return {};
    const auto token =
        QUuid::createUuid().toString(QUuid::WithoutBraces).toLatin1();
    auto lease = std::make_shared<const PlaylistLease>(
        PlaylistLease{QString("http://127.0.0.1:%1/%2/master.m3u8")
                          .arg(port)
                          .arg(QString::fromLatin1(token)),
                      std::move(master), std::move(video), std::move(audio)});
    entries.insert(token, lease);
    return lease;
  }
};
