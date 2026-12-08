#include "umbrielipc.hpp"

#include <qjsonarray.h>
#include <qjsondocument.h>
#include <qloggingcategory.h>

#include <utility>

namespace caelestia::shell::umbriel {

using Qt::StringLiterals::operator""_s;

namespace {

Q_LOGGING_CATEGORY(lcIpc, "caelestia.umbriel.ipc", QtInfoMsg)

constexpr int RECONNECT_INTERVAL = 1000;

QByteArray toLine(const QJsonObject& object) {
    return QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n';
}

} // namespace

UmbrielIpc::UmbrielIpc(QString path, QStringList events, QObject* parent)
    : QObject(parent)
    , m_path(std::move(path))
    , m_events(std::move(events)) {
    m_reconnectTimer.setSingleShot(true);
    m_reconnectTimer.setInterval(RECONNECT_INTERVAL);

    QObject::connect(&m_reconnectTimer, &QTimer::timeout, this, &UmbrielIpc::start);
    QObject::connect(&m_socket, &QLocalSocket::connected, this, &UmbrielIpc::onConnected);
    QObject::connect(&m_socket, &QLocalSocket::disconnected, this, &UmbrielIpc::onDisconnected);
    QObject::connect(&m_socket, &QLocalSocket::readyRead, this, &UmbrielIpc::onReadyRead);
    QObject::connect(&m_socket, &QLocalSocket::errorOccurred, this, [this](QLocalSocket::LocalSocketError error) {
        qCWarning(lcIpc) << "Socket error:" << error << m_socket.errorString();
        if (m_socket.state() != QLocalSocket::ConnectedState)
            m_reconnectTimer.start();
    });
}

UmbrielIpc::~UmbrielIpc() {
    // The socket disconnects when it is destroyed, at which point the members used to handle that are already gone
    QObject::disconnect(&m_socket, nullptr, this, nullptr);
}

bool UmbrielIpc::connected() const {
    return m_socket.state() == QLocalSocket::ConnectedState;
}

void UmbrielIpc::start() {
    if (m_socket.state() == QLocalSocket::UnconnectedState)
        m_socket.connectToServer(m_path);
}

void UmbrielIpc::request(const QJsonObject& request, Callback callback) {
    m_queue.enqueue({ toLine(request), std::move(callback) });
    sendNext();
}

void UmbrielIpc::onConnected() {
    // Subscribing is answered with the current state of each event rather than a reply
    m_socket.write(toLine({
        { u"cmd"_s, u"subscribe"_s },
        { u"events"_s, QJsonArray::fromStringList(m_events) },
    }));
    // Umbriel drops clients which don't send anything within a second, and loading the shell can block for longer
    m_socket.flush();

    emit connectedChanged();
    sendNext();
}

void UmbrielIpc::onDisconnected() {
    qCWarning(lcIpc) << "Disconnected from Umbriel, reconnecting";

    // The request in flight may have been handled and not be safe to repeat (e.g. toggles), so fail it. The others
    // haven't been sent yet, so they can wait until we are connected again.
    if (std::exchange(m_inFlight, false)) {
        const auto request = m_queue.dequeue();
        if (request.callback)
            request.callback(false, u"disconnected"_s);
    }

    emit connectedChanged();
    m_reconnectTimer.start();
}

void UmbrielIpc::onReadyRead() {
    while (m_socket.canReadLine())
        handleLine(m_socket.readLine());
}

void UmbrielIpc::handleLine(const QByteArray& line) {
    QJsonParseError error{};
    const auto object = QJsonDocument::fromJson(line, &error).object();
    if (error.error != QJsonParseError::NoError) {
        qCWarning(lcIpc) << "Malformed message:" << error.errorString();
        return;
    }

    if (const auto event = object.value(u"event"_s); event.isString()) {
        emit eventReceived(event.toString(), object.value(u"data"_s));
        return;
    }

    const bool ok = !object.contains(u"err"_s);
    if (!m_inFlight) {
        // Only a rejected subscription gets a reply without a request
        qCWarning(lcIpc) << "Unexpected reply:" << line.trimmed();
        return;
    }

    const auto request = m_queue.dequeue();
    m_inFlight = false;

    if (request.callback)
        request.callback(ok, object.value(ok ? u"ok"_s : u"err"_s));
    else if (!ok)
        qCWarning(lcIpc) << "Request failed:" << request.payload.trimmed() << object.value(u"err"_s).toString();

    sendNext();
}

void UmbrielIpc::sendNext() {
    if (m_inFlight || m_queue.isEmpty() || !connected())
        return;

    m_inFlight = true;
    m_socket.write(m_queue.head().payload);
    m_socket.flush();
}

} // namespace caelestia::shell::umbriel
