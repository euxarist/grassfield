#include "camera.h"

#include "bounds.h"
#include "picture.h"

#include <QDir>
#include <QFile>

#include <algorithm>
#include <cerrno>
#include <cstring>

#include <fcntl.h>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <sys/utsname.h>
#include <unistd.h>

namespace grassfield::phonecamera {

namespace {

// As packaging/phone-camera/modprobe.conf names it.
constexpr QLatin1String kOwn("Phone Camera");

QByteArray line(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.read(256).trimmed() : QByteArray();
}

class LoopbackCamera final : public Camera {
public:
    LoopbackCamera(int fd, const QString &name) : m_fd(fd), m_name(name) {}
    ~LoopbackCamera() override { ::close(m_fd); }
    QString name() const override { return m_name; }

    bool show(const QByteArray &picture) override
    {
        const ssize_t n = ::write(m_fd, picture.constData(), size_t(picture.size()));
        // A picture that does not find its place is one less, no more.
        return n >= 0 || errno == EAGAIN || errno == EINTR;
    }

private:
    int m_fd;
    QString m_name;
};

} // namespace

QList<Loopback> loopbacks(const QString &devices)
{
    QList<Loopback> out;
    const QStringList all = QDir(devices).entryList({QStringLiteral("video*")}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &device : all) {
        // Attributes that this module alone gives its devices.
        const QString about = devices + QLatin1Char('/') + device;
        if (!QFile::exists(about + QStringLiteral("/max_openers")) && !QFile::exists(about + QStringLiteral("/format")))
            continue;
        const Loopback one{QStringLiteral("/dev/") + device, QString::fromUtf8(line(about + QStringLiteral("/name")))};
        if (one.name == kOwn)
            out.prepend(one);
        else
            out.append(one);
    }
    return out;
}

std::unique_ptr<Camera> openLoopback(const QList<Loopback> &candidates)
{
    for (const Loopback &one : candidates) {
        const int fd = ::open(QFile::encodeName(one.path).constData(), O_RDWR | O_CLOEXEC | O_NONBLOCK | O_NOFOLLOW);
        if (fd < 0)
            continue;
        v4l2_capability about{};
        v4l2_format format{};
        format.type = V4L2_BUF_TYPE_VIDEO_OUTPUT;
        format.fmt.pix.width = limits::kWidth;
        format.fmt.pix.height = limits::kHeight;
        format.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;
        format.fmt.pix.field = V4L2_FIELD_NONE;
        format.fmt.pix.bytesperline = limits::kWidth * 2;
        format.fmt.pix.sizeimage = __u32(cameraBytes());
        format.fmt.pix.colorspace = V4L2_COLORSPACE_SRGB;
        const bool ours = ::ioctl(fd, VIDIOC_QUERYCAP, &about) == 0 && std::strncmp(reinterpret_cast<const char *>(about.driver), "v4l2 loopback", sizeof about.driver) == 0;
        if (ours && ::ioctl(fd, VIDIOC_S_FMT, &format) == 0 && format.fmt.pix.width == __u32(limits::kWidth) && format.fmt.pix.height == __u32(limits::kHeight)
            && format.fmt.pix.pixelformat == V4L2_PIX_FMT_YUYV) {
            v4l2_streamparm pace{};
            pace.type = V4L2_BUF_TYPE_VIDEO_OUTPUT;
            pace.parm.output.timeperframe = {1, limits::kFps};
            ::ioctl(fd, VIDIOC_S_PARM, &pace); // what it says of itself; the pictures come at the phone's own pace
            return std::make_unique<LoopbackCamera>(fd, one.name);
        }
        ::close(fd);
    }
    return nullptr;
}

QString kernelPackage()
{
    utsname system{};
    if (::uname(&system) != 0)
        return {};
    return QString::fromLatin1(line(QStringLiteral("/usr/lib/modules/%1/pkgbase").arg(QLatin1String(system.release))));
}

QString setupCommand(const QString &kernel)
{
    // Omarchy builds the module for these two of its kernels; for the others it is built on the computer, with the kernel's headers.
    const bool built = kernel == QLatin1String("linux-omarchy") || kernel == QLatin1String("linux-omarchy-eevdf");
    const bool plain = !kernel.isEmpty() && std::all_of(kernel.cbegin(), kernel.cend(), [](QChar c) {
        return (c >= QLatin1Char('a') && c <= QLatin1Char('z')) || (c >= QLatin1Char('0') && c <= QLatin1Char('9')) || c == QLatin1Char('-') || c == QLatin1Char('_');
    });
    const QString packages = built ? kernel + QStringLiteral("-v4l2loopback")
                                   : QStringLiteral("v4l2loopback-dkms %1-headers").arg(plain ? kernel : QStringLiteral("linux"));
    return QStringLiteral("sudo pacman -S --needed %1 && sudo modprobe v4l2loopback").arg(packages);
}

} // namespace grassfield::phonecamera
