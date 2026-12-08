#pragma once

#include <qjsonobject.h>
#include <qjsonvalue.h>
#include <qlocalsocket.h>
#include <qobject.h>
#include <qqueue.h>
#include <qtimer.h>

#include <functional>

namespace caelestia::shell::umbriel {

// Client for Umbriel's line based JSON socket.
//
// A subscribed connection stays open and keeps answering requests, so everything goes through a
// single socket. Requests are sent one at a time, which keeps them ordered and lets replies be
// matched without ids (the protocol has none).
class UmbrielIpc : public QObject {
    Q_OBJECT

public:
    using Callback = std::function<void(bool ok, const QJsonValue& result)>;

    explicit UmbrielIpc(QString path, QStringList events, QObject* parent = nullptr);
    ~UmbrielIpc() override;
    Q_DISABLE_COPY_MOVE(UmbrielIpc)

    [[nodiscard]] bool connected() const;

    void start();
    void request(const QJsonObject& request, Callback callback = {});

signals:
    void connectedChanged();
    void eventReceived(const QString& event, const QJsonValue& data);

private:
    struct Request {
        QByteArray payload;
        Callback callback;
    };

    QString m_path;
    QStringList m_events;
    QLocalSocket m_socket;
    QTimer m_reconnectTimer;
    QQueue<Request> m_queue;
    bool m_inFlight = false;

    void onConnected();
    void onDisconnected();
    void onReadyRead();
    void handleLine(const QByteArray& line);
    void sendNext();
};

} // namespace caelestia::shell::umbriel
