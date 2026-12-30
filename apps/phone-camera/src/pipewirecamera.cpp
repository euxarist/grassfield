#include "camera.h"

#include "bounds.h"
#include "picture.h"

#include <cstring>

#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>

namespace grassfield::phonecamera {

namespace {

// A camera among the nodes of PipeWire: the portal shows those of the class Video/Source with the role Camera to the apps that ask it. The
// pictures come from Qt's thread and leave on PipeWire's, under its lock. The struct passes its own address to PipeWire: it stays where it is.
class PipeWireCamera final : public Camera {
public:
    PipeWireCamera() = default;
    ~PipeWireCamera() override
    {
        if (m_loop)
            pw_thread_loop_stop(m_loop);
        if (m_stream)
            pw_stream_destroy(m_stream);
        if (m_loop)
            pw_thread_loop_destroy(m_loop);
        pw_deinit();
    }

    bool start()
    {
        pw_init(nullptr, nullptr);
        m_loop = pw_thread_loop_new("phone-camera", nullptr);
        if (!m_loop)
            return false;
        pw_properties *about = pw_properties_new(PW_KEY_MEDIA_TYPE, "Video", PW_KEY_MEDIA_CATEGORY, "Capture", PW_KEY_MEDIA_ROLE, "Camera", PW_KEY_MEDIA_CLASS, "Video/Source",
                                                 PW_KEY_NODE_NAME, "grassfield-phone-camera", PW_KEY_NODE_DESCRIPTION, kName,
                                                 // After the camera of the computer: chosen by the person, never in its place.
                                                 PW_KEY_PRIORITY_SESSION, "400", nullptr);
        m_stream = pw_stream_new_simple(pw_thread_loop_get_loop(m_loop), kName, about, &kEvents, this);
        if (!m_stream)
            return false;
        uint8_t space[1024];
        spa_pod_builder builder = SPA_POD_BUILDER_INIT(space, sizeof space);
        const spa_rectangle size = SPA_RECTANGLE(uint32_t(limits::kWidth), uint32_t(limits::kHeight));
        const spa_fraction usual = SPA_FRACTION(limits::kFps, 1), least = SPA_FRACTION(0, 1), most = SPA_FRACTION(60, 1);
        const spa_pod *format = static_cast<const spa_pod *>(spa_pod_builder_add_object(
            &builder, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat, SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video), SPA_FORMAT_mediaSubtype,
            SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw), SPA_FORMAT_VIDEO_format, SPA_POD_Id(SPA_VIDEO_FORMAT_YUY2), SPA_FORMAT_VIDEO_size, SPA_POD_Rectangle(&size),
            SPA_FORMAT_VIDEO_framerate, SPA_POD_CHOICE_RANGE_Fraction(&usual, &least, &most)));
        if (pw_stream_connect(m_stream, PW_DIRECTION_OUTPUT, PW_ID_ANY, pw_stream_flags(PW_STREAM_FLAG_DRIVER | PW_STREAM_FLAG_MAP_BUFFERS), &format, 1) != 0)
            return false;
        return pw_thread_loop_start(m_loop) == 0;
    }

    QString name() const override { return QLatin1String(kName); }

    bool show(const QByteArray &picture) override
    {
        pw_thread_loop_lock(m_loop);
        const char *why = nullptr;
        const pw_stream_state state = pw_stream_get_state(m_stream, &why);
        m_picture = picture;
        if (state == PW_STREAM_STATE_STREAMING)
            pw_stream_trigger_process(m_stream);
        pw_thread_loop_unlock(m_loop);
        return state != PW_STREAM_STATE_ERROR && state != PW_STREAM_STATE_UNCONNECTED;
    }

private:
    static constexpr char kName[] = "Phone Camera";

    static void formatChanged(void *self, uint32_t id, const spa_pod *param)
    {
        if (!param || id != SPA_PARAM_Format)
            return;
        uint8_t space[256];
        spa_pod_builder builder = SPA_POD_BUILDER_INIT(space, sizeof space);
        const spa_pod *buffers = static_cast<const spa_pod *>(spa_pod_builder_add_object(
            &builder, SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers, SPA_PARAM_BUFFERS_buffers, SPA_POD_CHOICE_RANGE_Int(4, 2, 8), SPA_PARAM_BUFFERS_blocks, SPA_POD_Int(1),
            SPA_PARAM_BUFFERS_size, SPA_POD_Int(int(cameraBytes())), SPA_PARAM_BUFFERS_stride, SPA_POD_Int(limits::kWidth * 2)));
        pw_stream_update_params(static_cast<PipeWireCamera *>(self)->m_stream, &buffers, 1);
    }

    // On the thread of the loop, whose lock show() holds while it changes the picture.
    static void process(void *self)
    {
        const auto *camera = static_cast<const PipeWireCamera *>(self);
        pw_buffer *buffer = pw_stream_dequeue_buffer(camera->m_stream);
        if (!buffer)
            return;
        spa_data &data = buffer->buffer->datas[0];
        const bool room = data.data && data.maxsize >= size_t(camera->m_picture.size()) && !camera->m_picture.isEmpty();
        if (room)
            std::memcpy(data.data, camera->m_picture.constData(), size_t(camera->m_picture.size()));
        data.chunk->offset = 0;
        data.chunk->stride = limits::kWidth * 2;
        data.chunk->size = room ? uint32_t(camera->m_picture.size()) : 0;
        pw_stream_queue_buffer(camera->m_stream, buffer);
    }

    static const pw_stream_events kEvents;

    pw_thread_loop *m_loop = nullptr;
    pw_stream *m_stream = nullptr;
    QByteArray m_picture;
};

const pw_stream_events PipeWireCamera::kEvents = [] {
    pw_stream_events events{};
    events.version = PW_VERSION_STREAM_EVENTS;
    events.param_changed = &PipeWireCamera::formatChanged;
    events.process = &PipeWireCamera::process;
    return events;
}();

} // namespace

std::unique_ptr<Camera> openPipeWire()
{
    auto camera = std::make_unique<PipeWireCamera>();
    if (!camera->start())
        return nullptr;
    return camera;
}

} // namespace grassfield::phonecamera
