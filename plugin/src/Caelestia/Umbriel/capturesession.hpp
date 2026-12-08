#pragma once

#include <qhash.h>
#include <qimage.h>
#include <qobject.h>
#include <qtimer.h>

#include <memory>
#include <optional>

struct ext_foreign_toplevel_handle_v1;
struct ext_foreign_toplevel_image_capture_source_manager_v1;
struct ext_foreign_toplevel_list_v1;
struct ext_image_copy_capture_frame_v1;
struct ext_image_copy_capture_manager_v1;
struct ext_image_copy_capture_session_v1;
struct wl_buffer;
struct wl_registry;
struct wl_shm;

namespace caelestia::shell::umbriel {

// The Wayland globals needed to capture windows, and the windows which can be captured.
//
// Quickshell's ScreencopyView can only capture windows through hyprland-toplevel-export, so this talks
// to the ext-image-copy-capture protocols instead. All of it runs on the GUI thread, because Qt
// dispatches the display's default queue there.
class CaptureManager : public QObject {
    Q_OBJECT

public:
    // Null if not running on Wayland
    static CaptureManager* instance();

    [[nodiscard]] wl_shm* shm() const;

    // Start capturing the window with the given ext-foreign-toplevel-list identifier.
    // Returns null if there is no such window, or if the compositor doesn't support it.
    [[nodiscard]] ext_image_copy_capture_session_v1* createSession(const QString& identifier) const;

    static void flush();

signals:
    // A window became available, or the globals did
    void sourcesChanged();

private:
    struct Listeners;

    wl_shm* m_shm = nullptr;
    ext_foreign_toplevel_list_v1* m_toplevelList = nullptr;
    ext_foreign_toplevel_image_capture_source_manager_v1* m_sourceManager = nullptr;
    ext_image_copy_capture_manager_v1* m_captureManager = nullptr;
    QHash<ext_foreign_toplevel_handle_v1*, QString> m_toplevels;

    explicit CaptureManager(QObject* parent);
};

// A stream of frames from a window
class CaptureSession : public QObject {
    Q_OBJECT

public:
    explicit CaptureSession(
        CaptureManager* manager, ext_image_copy_capture_session_v1* session, bool live, QObject* parent = nullptr);
    ~CaptureSession() override;
    Q_DISABLE_COPY_MOVE(CaptureSession)

    void setLive(bool live);

signals:
    void frameReady(const QImage& frame);
    void stopped();

private:
    struct Listeners;
    struct Buffer;

    CaptureManager* const m_manager;
    ext_image_copy_capture_session_v1* m_session;
    ext_image_copy_capture_frame_v1* m_frame = nullptr;
    std::unique_ptr<Buffer> m_buffer;
    QTimer m_frameTimer;
    bool m_live;
    bool m_hasFrame = false;

    // Constraints sent by the compositor, which apply once it is done sending them
    QSize m_size;
    std::optional<uint32_t> m_format;

    void captureFrame();
    void onFrameReady();
    void onFrameFailed(uint32_t reason);
    void destroyFrame();
};

} // namespace caelestia::shell::umbriel
