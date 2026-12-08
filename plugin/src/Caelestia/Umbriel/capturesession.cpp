#include "capturesession.hpp"

#include <qguiapplication.h>
#include <qguiapplication_platform.h>
#include <qloggingcategory.h>

#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <utility>

#include "ext-foreign-toplevel-list-v1-client-protocol.h"
#include "ext-image-capture-source-v1-client-protocol.h"
#include "ext-image-copy-capture-v1-client-protocol.h"

namespace caelestia::shell::umbriel {

namespace {

Q_LOGGING_CATEGORY(lcCapture, "caelestia.umbriel.capture", QtInfoMsg)

// Frames are copied through the CPU, so don't take more than a preview needs
constexpr int FRAME_INTERVAL = 66;

struct Format {
    uint32_t shm;
    QImage::Format image;
};

// In order of preference. Window contents are always premultiplied.
constexpr std::array FORMATS{
    Format{ WL_SHM_FORMAT_ARGB8888, QImage::Format_ARGB32_Premultiplied },
    Format{ WL_SHM_FORMAT_XRGB8888, QImage::Format_RGB32 },
    Format{ WL_SHM_FORMAT_ABGR8888, QImage::Format_RGBA8888_Premultiplied },
    Format{ WL_SHM_FORMAT_XBGR8888, QImage::Format_RGBX8888 },
    Format{ WL_SHM_FORMAT_ARGB2101010, QImage::Format_A2RGB30_Premultiplied },
    Format{ WL_SHM_FORMAT_XRGB2101010, QImage::Format_RGB30 },
    Format{ WL_SHM_FORMAT_ABGR2101010, QImage::Format_A2BGR30_Premultiplied },
    Format{ WL_SHM_FORMAT_XBGR2101010, QImage::Format_BGR30 },
};

constexpr int BYTES_PER_PIXEL = 4; // Same for all of the above

wl_display* display() {
    const auto* const app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    return app ? app->display() : nullptr;
}

} // namespace

struct CaptureManager::Listeners {
    static void global(void* data, wl_registry* registry, uint32_t name, const char* interface, uint32_t /*version*/) {
        auto* const self = static_cast<CaptureManager*>(data);
        const auto bind = [&](const wl_interface& type) {
            return std::strcmp(interface, type.name) == 0 ? wl_registry_bind(registry, name, &type, 1) : nullptr;
        };

        if (auto* const shm = bind(wl_shm_interface)) {
            self->m_shm = static_cast<wl_shm*>(shm);
        } else if (auto* const list = bind(ext_foreign_toplevel_list_v1_interface)) {
            self->m_toplevelList = static_cast<ext_foreign_toplevel_list_v1*>(list);
            ext_foreign_toplevel_list_v1_add_listener(self->m_toplevelList, &LIST, self);
        } else if (auto* const sourceManager = bind(ext_foreign_toplevel_image_capture_source_manager_v1_interface)) {
            self->m_sourceManager = static_cast<ext_foreign_toplevel_image_capture_source_manager_v1*>(sourceManager);
        } else if (auto* const captureManager = bind(ext_image_copy_capture_manager_v1_interface)) {
            self->m_captureManager = static_cast<ext_image_copy_capture_manager_v1*>(captureManager);
        } else {
            return;
        }
        emit self->sourcesChanged();
    }

    static void globalRemove(void* /*data*/, wl_registry* /*registry*/, uint32_t /*name*/) {}

    static void toplevel(void* data, ext_foreign_toplevel_list_v1* /*list*/, ext_foreign_toplevel_handle_v1* handle) {
        ext_foreign_toplevel_handle_v1_add_listener(handle, &HANDLE, data);
    }

    static void finished(void* /*data*/, ext_foreign_toplevel_list_v1* /*list*/) {}

    static void closed(void* data, ext_foreign_toplevel_handle_v1* handle) {
        static_cast<CaptureManager*>(data)->m_toplevels.remove(handle);
        ext_foreign_toplevel_handle_v1_destroy(handle);
    }

    static void done(void* /*data*/, ext_foreign_toplevel_handle_v1* /*handle*/) {}

    static void title(void* /*data*/, ext_foreign_toplevel_handle_v1* /*handle*/, const char* /*title*/) {}

    static void appId(void* /*data*/, ext_foreign_toplevel_handle_v1* /*handle*/, const char* /*appId*/) {}

    static void identifier(void* data, ext_foreign_toplevel_handle_v1* handle, const char* identifier) {
        auto* const self = static_cast<CaptureManager*>(data);
        self->m_toplevels.insert(handle, QString::fromUtf8(identifier));
        emit self->sourcesChanged();
    }

    static constexpr wl_registry_listener REGISTRY{ global, globalRemove };
    static constexpr ext_foreign_toplevel_list_v1_listener LIST{ toplevel, finished };
    static constexpr ext_foreign_toplevel_handle_v1_listener HANDLE{ closed, done, title, appId, identifier };
};

CaptureManager::CaptureManager(QObject* parent)
    : QObject(parent) {
    wl_registry_add_listener(wl_display_get_registry(display()), &Listeners::REGISTRY, this);
    flush();
}

CaptureManager* CaptureManager::instance() {
    static auto* const instance = display() ? new CaptureManager(qGuiApp) : nullptr;
    return instance;
}

wl_shm* CaptureManager::shm() const {
    return m_shm;
}

ext_image_copy_capture_session_v1* CaptureManager::createSession(const QString& identifier) const {
    auto* const toplevel = m_toplevels.key(identifier);
    if (!toplevel || !m_shm || !m_sourceManager || !m_captureManager)
        return nullptr;

    auto* const source = ext_foreign_toplevel_image_capture_source_manager_v1_create_source(m_sourceManager, toplevel);
    auto* const session = ext_image_copy_capture_manager_v1_create_session(m_captureManager, source, 0);
    ext_image_capture_source_v1_destroy(source); // Doesn't affect the session
    return session;
}

void CaptureManager::flush() {
    wl_display_flush(display());
}

// A chunk of memory shared with the compositor
struct CaptureSession::Buffer {
    QSize size;
    uint32_t format = 0;
    qsizetype stride = 0;
    size_t bytes = 0;
    void* data = nullptr;
    wl_buffer* buffer = nullptr;

    static std::unique_ptr<Buffer> create(wl_shm* shm, QSize size, uint32_t format) {
        const auto stride = size.width() * BYTES_PER_PIXEL;
        const auto bytes = stride * size.height();

        const int fd = memfd_create("caelestia-capture", MFD_CLOEXEC | MFD_ALLOW_SEALING);
        if (fd < 0)
            return nullptr;
        if (ftruncate(fd, bytes) < 0) {
            close(fd);
            return nullptr;
        }

        auto* const data = mmap(nullptr, static_cast<size_t>(bytes), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (data == MAP_FAILED) { // NOLINT(performance-no-int-to-ptr)
            close(fd);
            return nullptr;
        }

        auto* const pool = wl_shm_create_pool(shm, fd, bytes);
        auto result = std::make_unique<Buffer>();
        result->size = size;
        result->format = format;
        result->stride = stride;
        result->bytes = static_cast<size_t>(bytes);
        result->data = data;
        result->buffer = wl_shm_pool_create_buffer(pool, 0, size.width(), size.height(), stride, format);
        wl_shm_pool_destroy(pool);
        close(fd);
        return result;
    }

    Buffer() = default;

    ~Buffer() {
        wl_buffer_destroy(buffer);
        munmap(data, bytes);
    }

    Q_DISABLE_COPY_MOVE(Buffer)
};

struct CaptureSession::Listeners {
    static CaptureSession* self(void* data) { return static_cast<CaptureSession*>(data); }

    static void bufferSize(
        void* data, ext_image_copy_capture_session_v1* /*session*/, uint32_t width, uint32_t height) {
        self(data)->m_size = { static_cast<int>(width), static_cast<int>(height) };
        self(data)->m_format.reset(); // First event whenever the constraints change
    }

    static void shmFormat(void* data, ext_image_copy_capture_session_v1* /*session*/, uint32_t format) {
        const auto rank = [](uint32_t f) {
            return std::ranges::distance(FORMATS.begin(), std::ranges::find(FORMATS, f, &Format::shm));
        };
        auto& current = self(data)->m_format;
        if (std::cmp_less(rank(format), FORMATS.size()) && (!current || rank(format) < rank(*current)))
            current = format;
    }

    static void dmabufDevice(void* /*data*/, ext_image_copy_capture_session_v1* /*session*/, wl_array* /*device*/) {}

    static void dmabufFormat(
        void* /*data*/, ext_image_copy_capture_session_v1* /*session*/, uint32_t /*format*/, wl_array* /*modifiers*/) {}

    static void done(void* data, ext_image_copy_capture_session_v1* /*session*/) {
        // If a frame is in progress it will fail and then be retried with the new constraints
        if (!self(data)->m_frame)
            self(data)->captureFrame();
    }

    static void sessionStopped(void* data, ext_image_copy_capture_session_v1* /*session*/) {
        emit self(data)->stopped();
    }

    static void transform(void* /*data*/, ext_image_copy_capture_frame_v1* /*frame*/, uint32_t /*transform*/) {}

    static void damage(void* /*data*/, ext_image_copy_capture_frame_v1* /*frame*/, int32_t /*x*/, int32_t /*y*/,
        int32_t /*width*/, int32_t /*height*/) {}

    static void presentationTime(void* /*data*/, ext_image_copy_capture_frame_v1* /*frame*/, uint32_t /*secHi*/,
        uint32_t /*secLo*/, uint32_t /*nsec*/) {}

    static void ready(void* data, ext_image_copy_capture_frame_v1* /*frame*/) { self(data)->onFrameReady(); }

    static void failed(void* data, ext_image_copy_capture_frame_v1* /*frame*/, uint32_t reason) {
        self(data)->onFrameFailed(reason);
    }

    static constexpr ext_image_copy_capture_session_v1_listener SESSION{ bufferSize, shmFormat, dmabufDevice,
        dmabufFormat, done, sessionStopped };
    static constexpr ext_image_copy_capture_frame_v1_listener FRAME{ transform, damage, presentationTime, ready,
        failed };
};

CaptureSession::CaptureSession(
    CaptureManager* manager, ext_image_copy_capture_session_v1* session, bool live, QObject* parent)
    : QObject(parent)
    , m_manager(manager)
    , m_session(session)
    , m_live(live) {
    m_frameTimer.setSingleShot(true);
    m_frameTimer.setInterval(FRAME_INTERVAL);
    QObject::connect(&m_frameTimer, &QTimer::timeout, this, &CaptureSession::captureFrame);

    ext_image_copy_capture_session_v1_add_listener(m_session, &Listeners::SESSION, this);
    CaptureManager::flush();
}

CaptureSession::~CaptureSession() {
    destroyFrame();
    ext_image_copy_capture_session_v1_destroy(m_session);
    CaptureManager::flush();
}

void CaptureSession::setLive(bool live) {
    if (m_live == live)
        return;

    m_live = live;
    if (m_live && m_hasFrame && !m_frame)
        m_frameTimer.start();
    else if (!m_live && m_hasFrame)
        m_frameTimer.stop();
}

void CaptureSession::captureFrame() {
    if (m_frame || m_size.isEmpty())
        return;

    if (!m_format) {
        qCWarning(lcCapture) << "No supported format to capture window with";
        return;
    }

    if (!m_buffer || m_buffer->size != m_size || m_buffer->format != *m_format) {
        m_buffer = Buffer::create(m_manager->shm(), m_size, *m_format);
        if (!m_buffer) {
            qCWarning(lcCapture) << "Failed to allocate a buffer of size" << m_size;
            return;
        }
    }

    // The compositor waits for the window to change before finishing any frame but the first, so
    // this is idle for as long as the window is
    m_frame = ext_image_copy_capture_session_v1_create_frame(m_session);
    ext_image_copy_capture_frame_v1_add_listener(m_frame, &Listeners::FRAME, this);
    ext_image_copy_capture_frame_v1_attach_buffer(m_frame, m_buffer->buffer);
    ext_image_copy_capture_frame_v1_damage_buffer(m_frame, 0, 0, m_size.width(), m_size.height());
    ext_image_copy_capture_frame_v1_capture(m_frame);
    CaptureManager::flush();
}

void CaptureSession::onFrameReady() {
    destroyFrame();

    const auto* const format = std::ranges::find(FORMATS, m_buffer->format, &Format::shm);
    const QImage view(static_cast<const uchar*>(m_buffer->data), m_buffer->size.width(), m_buffer->size.height(),
        m_buffer->stride, format->image);
    const auto frame = view.copy(); // The buffer is reused for the next frame

    m_hasFrame = true;
    if (m_live)
        m_frameTimer.start();
    emit frameReady(frame);
}

void CaptureSession::onFrameFailed(uint32_t reason) {
    destroyFrame();

    if (reason == EXT_IMAGE_COPY_CAPTURE_FRAME_V1_FAILURE_REASON_STOPPED)
        return; // The session also gets an event for this

    // Either the constraints changed or something unknown went wrong. Retry after a delay to avoid spinning.
    m_frameTimer.start();
}

void CaptureSession::destroyFrame() {
    if (auto* const frame = std::exchange(m_frame, nullptr))
        ext_image_copy_capture_frame_v1_destroy(frame);
}

} // namespace caelestia::shell::umbriel
