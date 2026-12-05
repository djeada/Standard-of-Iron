#include "tcp_link.h"

#include <QElapsedTimer>
#include <QHostAddress>
#include <QMetaObject>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QTimer>

#include <deque>
#include <mutex>

namespace Game::Net {
namespace {

constexpr int k_heartbeat_ms = 1000;
constexpr qint64 k_silence_limit_ms = 20000;
constexpr int k_connect_limit_ms = 10000;
constexpr qint64 k_max_unsent_bytes = 192LL * 1024 * 1024;

// Shared by the game thread and the network thread.
struct Channel {
  std::mutex mutex;
  std::deque<Message> inbox;
  QByteArray outbox;
  bool open = true;
  bool closing = false;
};

// Owns the socket. Lives on the network thread and deletes itself there.
class Pump final : public QObject {
public:
  explicit Pump(std::shared_ptr<Channel> channel)
      : m_channel(std::move(channel)) {}

  void adopt(QTcpSocket* socket) {
    m_socket = socket;
    m_socket->setParent(this);
    m_socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    QObject::connect(m_socket, &QTcpSocket::readyRead, this, [this] { read(); });
    QObject::connect(m_socket, &QTcpSocket::disconnected, this, [this] { finish(); });
    QObject::connect(m_socket, &QTcpSocket::errorOccurred, this, [this] { finish(); });
    QObject::connect(m_socket, &QTcpSocket::connected, this, [this] { write(); });
    m_heard.start();
    QObject::connect(thread(), &QThread::finished, this, &QObject::deleteLater);
    auto* heartbeat = new QTimer(this);
    QObject::connect(heartbeat, &QTimer::timeout, this, [this] { beat(); });
    heartbeat->start(k_heartbeat_ms);
    if (m_socket->state() == QAbstractSocket::ConnectedState) {
      read();
      write();
    }
  }

  void write() {
    if (m_socket == nullptr || m_socket->state() != QAbstractSocket::ConnectedState) {
      return;
    }
    QByteArray bytes;
    bool closing = false;
    {
      const std::lock_guard lock(m_channel->mutex);
      bytes.swap(m_channel->outbox);
      closing = m_channel->closing;
    }
    if (!bytes.isEmpty()) {
      m_socket->write(bytes);
      m_socket->flush();
    }
    if (m_socket->bytesToWrite() > k_max_unsent_bytes) {
      finish();
    } else if (closing) {
      m_socket->disconnectFromHost();
    }
  }

private:
  void read() {
    collect();
    m_heard.restart();
    if (m_decoder.failed()) {
      finish();
    }
  }

  void beat() {
    const bool connected = m_socket->state() == QAbstractSocket::ConnectedState;
    bool abandoned = false;
    {
      const std::lock_guard lock(m_channel->mutex);
      abandoned = m_channel->closing && !connected;
    }
    if (abandoned ||
        m_heard.elapsed() > (connected ? k_silence_limit_ms : k_connect_limit_ms)) {
      finish();
      return;
    }
    if (connected) {
      m_socket->write(encode({MessageType::Ping, {}, {}}));
    }
  }

  void collect() {
    m_decoder.feed(m_socket->readAll());
    while (auto message = m_decoder.next()) {
      if (message->type != MessageType::Ping) {
        const std::lock_guard lock(m_channel->mutex);
        m_channel->inbox.push_back(std::move(*message));
      }
    }
  }

  void finish() {
    if (m_finished) {
      return;
    }
    m_finished = true;
    if (m_socket != nullptr) {
      // A refusal or a goodbye often arrives together with the disconnect.
      collect();
      m_socket->disconnect(this);
      m_socket->abort();
    }
    {
      const std::lock_guard lock(m_channel->mutex);
      m_channel->open = false;
    }
    deleteLater();
  }

  std::shared_ptr<Channel> m_channel;
  QTcpSocket* m_socket = nullptr;
  Decoder m_decoder;
  QElapsedTimer m_heard;
  bool m_finished = false;
};

// One thread serves every connection. It stops when the last user releases it.
class NetworkThread {
public:
  NetworkThread() {
    m_anchor.moveToThread(&m_thread);
    m_thread.setObjectName(QStringLiteral("soi-network"));
    m_thread.start();
  }

  ~NetworkThread() {
    // Flush what the game queued before closing, then stop.
    QMetaObject::invokeMethod(&m_anchor, [] {}, Qt::BlockingQueuedConnection);
    m_thread.quit();
    m_thread.wait();
  }

  NetworkThread(const NetworkThread&) = delete;
  auto operator=(const NetworkThread&) -> NetworkThread& = delete;

  [[nodiscard]] auto thread() -> QThread* { return &m_thread; }
  [[nodiscard]] auto anchor() -> QObject* { return &m_anchor; }

  static auto shared() -> std::shared_ptr<NetworkThread> {
    static std::mutex mutex;
    static std::weak_ptr<NetworkThread> existing;
    const std::lock_guard lock(mutex);
    auto thread = existing.lock();
    if (thread == nullptr) {
      thread = std::make_shared<NetworkThread>();
      existing = thread;
    }
    return thread;
  }

private:
  QThread m_thread;
  QObject m_anchor;
};

class TcpLink final : public Link {
public:
  TcpLink(std::shared_ptr<NetworkThread> network,
          std::shared_ptr<Channel> channel,
          Pump* pump)
      : m_network(std::move(network))
      , m_channel(std::move(channel))
      , m_pump(pump) {}

  ~TcpLink() override { close(); }

  void send(const Message& message) override {
    {
      const std::lock_guard lock(m_channel->mutex);
      if (!m_channel->open || m_channel->closing) {
        return;
      }
      m_channel->outbox += encode(message);
    }
    wake();
  }

  auto receive() -> std::optional<Message> override {
    const std::lock_guard lock(m_channel->mutex);
    if (m_channel->inbox.empty()) {
      return std::nullopt;
    }
    Message message = std::move(m_channel->inbox.front());
    m_channel->inbox.pop_front();
    return message;
  }

  auto open() const -> bool override {
    const std::lock_guard lock(m_channel->mutex);
    return m_channel->open && !m_channel->closing;
  }

  void close() override {
    {
      const std::lock_guard lock(m_channel->mutex);
      if (m_channel->closing) {
        return;
      }
      m_channel->closing = true;
    }
    wake();
  }

private:
  void wake() {
    // Posted through the thread's anchor: the pump may already have gone.
    QMetaObject::invokeMethod(
        m_network->anchor(),
        [pump = m_pump] {
          if (pump != nullptr) {
            pump->write();
          }
        },
        Qt::QueuedConnection);
  }

  std::shared_ptr<NetworkThread> m_network;
  std::shared_ptr<Channel> m_channel;
  QPointer<Pump> m_pump;
};

} // namespace

struct TcpListener::State {
  std::shared_ptr<NetworkThread> network = NetworkThread::shared();
  QTcpServer* server = nullptr;
  std::mutex mutex;
  std::deque<std::unique_ptr<Link>> accepted;
  std::uint16_t port = 0;
  QString error;
};

TcpListener::TcpListener()
    : m_state(std::make_unique<State>()) {
}

TcpListener::~TcpListener() {
  QMetaObject::invokeMethod(
      m_state->network->anchor(),
      [state = m_state.get()] {
        delete state->server;
        state->server = nullptr;
      },
      Qt::BlockingQueuedConnection);
}

auto TcpListener::listen(std::uint16_t port) -> bool {
  bool listening = false;
  QMetaObject::invokeMethod(
      m_state->network->anchor(),
      [state = m_state.get(), port, &listening] {
        delete state->server;
        state->server = new QTcpServer;
        QObject::connect(
            state->server, &QTcpServer::newConnection, state->server, [state] {
              while (auto* socket = state->server->nextPendingConnection()) {
                auto channel = std::make_shared<Channel>();
                auto* pump = new Pump(channel);
                pump->adopt(socket);
                auto link = std::make_unique<TcpLink>(state->network, channel, pump);
                const std::lock_guard lock(state->mutex);
                state->accepted.push_back(std::move(link));
              }
            });
        listening = state->server->listen(QHostAddress::Any, port);
        state->port = state->server->serverPort();
        state->error = listening ? QString{} : state->server->errorString();
      },
      Qt::BlockingQueuedConnection);
  return listening;
}

auto TcpListener::port() const -> std::uint16_t {
  return m_state->port;
}

auto TcpListener::error() const -> QString {
  return m_state->error;
}

auto TcpListener::accept() -> std::unique_ptr<Link> {
  const std::lock_guard lock(m_state->mutex);
  if (m_state->accepted.empty()) {
    return nullptr;
  }
  auto link = std::move(m_state->accepted.front());
  m_state->accepted.pop_front();
  return link;
}

auto connect_tcp(const QString& host, std::uint16_t port) -> std::unique_ptr<Link> {
  auto network = NetworkThread::shared();
  auto channel = std::make_shared<Channel>();
  auto* pump = new Pump(channel);
  pump->moveToThread(network->thread());
  auto link = std::make_unique<TcpLink>(network, channel, pump);
  QMetaObject::invokeMethod(
      pump,
      [pump, host, port] {
        auto* socket = new QTcpSocket;
        pump->adopt(socket);
        socket->connectToHost(host, port);
      },
      Qt::QueuedConnection);
  return link;
}

} // namespace Game::Net
