#pragma once

#include <qimage.h>
#include <qqmlintegration.h>
#include <qquickitem.h>

#include "capturesession.hpp"

namespace caelestia::shell::umbriel {

// Shows the contents of a window, like Quickshell's ScreencopyView does on Hyprland
class ToplevelView : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT

    // Address of an UmbrielToplevel
    Q_PROPERTY(QString address READ address WRITE setAddress NOTIFY addressChanged)
    // Keep updating instead of only showing the first frame
    Q_PROPERTY(bool live READ live WRITE setLive NOTIFY liveChanged)
    Q_PROPERTY(bool hasContent READ hasContent NOTIFY contentChanged)
    // The implicit size is scaled to fit in this while keeping the aspect ratio. Ignored if either dimension is 0.
    Q_PROPERTY(QSizeF constraintSize READ constraintSize WRITE setConstraintSize NOTIFY constraintSizeChanged)

public:
    explicit ToplevelView(QQuickItem* parent = nullptr);

    [[nodiscard]] QString address() const;
    void setAddress(const QString& address);

    [[nodiscard]] bool live() const;
    void setLive(bool live);

    [[nodiscard]] bool hasContent() const;

    [[nodiscard]] QSizeF constraintSize() const;
    void setConstraintSize(QSizeF size);

signals:
    void addressChanged();
    void liveChanged();
    void contentChanged();
    void constraintSizeChanged();

protected:
    void componentComplete() override;
    void itemChange(ItemChange change, const ItemChangeData& value) override;
    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* data) override;

private:
    QString m_address;
    bool m_live = false;
    QSizeF m_constraintSize;
    CaptureSession* m_session = nullptr;
    QImage m_frame;
    bool m_frameDirty = false;

    void updateSession();
    void endSession();
    void setFrame(const QImage& frame);
    void updateImplicitSize();
};

} // namespace caelestia::shell::umbriel
