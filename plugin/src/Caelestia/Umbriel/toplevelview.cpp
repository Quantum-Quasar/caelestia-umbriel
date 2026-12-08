#include "toplevelview.hpp"

#include <qquickwindow.h>
#include <qsgimagenode.h>

#include <algorithm>
#include <utility>

namespace caelestia::shell::umbriel {

ToplevelView::ToplevelView(QQuickItem* parent)
    : QQuickItem(parent) {
    setFlag(ItemHasContents);

    // The window might not be known yet when this is created
    if (auto* const manager = CaptureManager::instance())
        QObject::connect(manager, &CaptureManager::sourcesChanged, this, &ToplevelView::updateSession);
}

QString ToplevelView::address() const {
    return m_address;
}

void ToplevelView::setAddress(const QString& address) {
    if (m_address == address)
        return;

    m_address = address;
    emit addressChanged();

    endSession();
    setFrame({});
    updateSession();
}

bool ToplevelView::live() const {
    return m_live;
}

void ToplevelView::setLive(bool live) {
    if (m_live == live)
        return;

    m_live = live;
    emit liveChanged();

    if (m_session)
        m_session->setLive(live);
}

bool ToplevelView::hasContent() const {
    return !m_frame.isNull();
}

QSizeF ToplevelView::constraintSize() const {
    return m_constraintSize;
}

void ToplevelView::setConstraintSize(QSizeF size) {
    if (m_constraintSize == size)
        return;

    m_constraintSize = size;
    emit constraintSizeChanged();
    updateImplicitSize();
}

void ToplevelView::componentComplete() {
    QQuickItem::componentComplete();
    updateSession();
}

void ToplevelView::itemChange(ItemChange change, const ItemChangeData& value) {
    if (change == ItemVisibleHasChanged)
        updateSession();
    QQuickItem::itemChange(change, value);
}

void ToplevelView::updateSession() {
    if (!isComponentComplete())
        return;

    if (!isVisible()) {
        endSession();
        return;
    }

    auto* const manager = CaptureManager::instance();
    if (m_session || m_address.isEmpty() || !manager)
        return;

    auto* const session = manager->createSession(m_address);
    if (!session)
        return;

    m_session = new CaptureSession(manager, session, m_live, this);
    QObject::connect(m_session, &CaptureSession::frameReady, this, &ToplevelView::setFrame);
    // Keeps showing the last frame, as the window is most likely closing
    QObject::connect(m_session, &CaptureSession::stopped, this, &ToplevelView::endSession);
}

void ToplevelView::endSession() {
    // This might be called from one of the session's signals
    if (auto* const session = std::exchange(m_session, nullptr))
        session->deleteLater();
}

void ToplevelView::setFrame(const QImage& frame) {
    const bool hadContent = hasContent();

    m_frame = frame;
    m_frameDirty = true;
    updateImplicitSize();
    update();

    if (hadContent != hasContent())
        emit contentChanged();
}

void ToplevelView::updateImplicitSize() {
    auto size = QSizeF(m_frame.size());
    if (size.isEmpty()) {
        setImplicitSize(0, 0);
        return;
    }

    qreal scale = 1;
    if (m_constraintSize.width() > 0)
        scale = std::min(scale, m_constraintSize.width() / size.width());
    if (m_constraintSize.height() > 0)
        scale = std::min(scale, m_constraintSize.height() / size.height());

    size *= scale;
    setImplicitSize(size.width(), size.height());
}

QSGNode* ToplevelView::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* /*data*/) {
    auto* node = static_cast<QSGImageNode*>(oldNode);

    if (m_frame.isNull() || width() <= 0 || height() <= 0) {
        delete node;
        m_frameDirty = true; // The next node needs a texture
        return nullptr;
    }

    if (!node) {
        node = window()->createImageNode();
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
        node->setMipmapFiltering(QSGTexture::Linear);
        m_frameDirty = true;
    }

    if (std::exchange(m_frameDirty, false))
        node->setTexture(window()->createTextureFromImage(m_frame, QQuickWindow::TextureHasMipmaps));
    node->setRect(boundingRect());

    return node;
}

} // namespace caelestia::shell::umbriel
