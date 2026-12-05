#include "device.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QVariantMap>

#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

extern "C" {
#include "c200_controls.h"
#include "c200_fov.h"
#include "c200_vendor.h"
}

namespace device {
namespace {

struct File {
    int fd;
    ~File() { if (fd >= 0) close(fd); }
};

QByteArray bytes(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().trimmed() : QByteArray();
}

bool isC200(const QString &sysPath) {
    return bytes(sysPath + "/device/../idVendor") == "291a"
        && bytes(sysPath + "/device/../idProduct") == "3369"
        && bytes(sysPath + "/index") == "0";
}

QString cameraPath() {
    const QDir entries("/dev/v4l/by-id");
    QString found;
    for (const auto &entry : entries.entryInfoList({"*-video-index0"}, QDir::Files | QDir::System)) {
        const QString node = QFileInfo(entry.canonicalFilePath()).fileName();
        if (!node.startsWith("video") || !isC200("/sys/class/video4linux/" + node))
            continue;
        if (!found.isEmpty())
            return {};
        found = entry.absoluteFilePath();
    }
    return found;
}

int verify(int fd) {
    struct stat info {};
    if (fstat(fd, &info) < 0)
        return errno;
    const auto path = QString("/sys/dev/char/%1:%2").arg(major(info.st_rdev)).arg(minor(info.st_rdev));
    if (!S_ISCHR(info.st_mode) || !isC200(path))
        return ENODEV;
    v4l2_capability capabilities {};
    if (ioctl(fd, VIDIOC_QUERYCAP, &capabilities) < 0)
        return errno;
    return (capabilities.device_caps & V4L2_CAP_VIDEO_CAPTURE) ? 0 : ENODEV;
}

int get(int fd, const c200_control_info &control, int &value) {
    switch (control.kind) {
    case C200_CONTROL_KIND_VENDOR_FOV: {
        uint16_t fov = 0;
        const int status = c200_fov_get(fd, &fov);
        value = fov;
        return status;
    }
    case C200_CONTROL_KIND_VENDOR_BOOL: {
        bool enabled = false;
        const int status = c200_vendor_get_bool(fd, control.id, &enabled);
        value = enabled;
        return status;
    }
    case C200_CONTROL_KIND_VENDOR_U8: {
        uint8_t setting = 0;
        const int status = c200_vendor_get_u8(fd, control.id, &setting);
        value = setting;
        return status;
    }
    default: {
        v4l2_control request {};
        request.id = control.id;
        const int status = ioctl(fd, VIDIOC_G_CTRL, &request);
        value = request.value;
        return status;
    }
    }
}

int set(int fd, const c200_control_info &control, int value) {
    if (control.kind == C200_CONTROL_KIND_VENDOR_FOV)
        return c200_fov_set(fd, value);
    if (control.kind == C200_CONTROL_KIND_VENDOR_BOOL)
        return c200_vendor_set_bool(fd, control.id, value != 0);
    v4l2_control request {};
    request.id = control.id;
    request.value = value;
    return ioctl(fd, VIDIOC_S_CTRL, &request);
}

std::optional<int> readZoom(int fd) {
    int value = 0;
    if (get(fd, *c200_find_control("zoom_absolute"), value) < 0)
        return std::nullopt;
    return value;
}

QVariantMap option(int value, QString label) {
    return {{"value", value}, {"label", std::move(label)}};
}

QVariantMap base(const c200_control_info &control) {
    QVariantMap result {{"key", control.name}, {"kind", "slider"}, {"enabled", true}};
    switch (control.kind) {
    case C200_CONTROL_KIND_VENDOR_FOV:
        result["kind"] = "menu";
        result["options"] = QVariantList {option(65, "65°"), option(78, "78°"), option(95, "95°")};
        break;
    case C200_CONTROL_KIND_VENDOR_BOOL:
    case C200_CONTROL_KIND_V4L2_BOOL:
        result["kind"] = "toggle";
        break;
    case C200_CONTROL_KIND_VENDOR_U8:
        result["kind"] = "read";
        result["enabled"] = false;
        break;
    default:
        break;
    }
    return result;
}

QVariantMap describe(int fd, const c200_control_info &control) {
    const QByteArray key(control.name);
    // AnkerWork calls this Optimize Brightness. Its readback always reports enabled (Debian #1147304).
    if (control.kind == C200_CONTROL_KIND_VENDOR_U8 || key == "hdr")
        return {};
    // On the verified C200, hue reads back changes without a repeatable change in video chroma.
    if (control.id == V4L2_CID_HUE && control.kind == C200_CONTROL_KIND_V4L2_INT)
        return {};
    QVariantMap row = base(control);
    if (control.kind >= C200_CONTROL_KIND_V4L2_BOOL) {
        v4l2_queryctrl query {};
        query.id = control.id;
        if (ioctl(fd, VIDIOC_QUERYCTRL, &query) < 0 || (query.flags & V4L2_CTRL_FLAG_DISABLED))
            return {};
        row["enabled"] = !(query.flags & (V4L2_CTRL_FLAG_INACTIVE | V4L2_CTRL_FLAG_READ_ONLY
                                          | V4L2_CTRL_FLAG_GRABBED));
        row["minimum"] = query.minimum;
        row["maximum"] = query.maximum;
        row["step"] = qMax(1, query.step);
        row["defaultValue"] = query.default_value;
        row["updatesControls"] = bool(query.flags & V4L2_CTRL_FLAG_UPDATE);
        if (control.kind == C200_CONTROL_KIND_V4L2_MENU) {
            QVariantList entries;
            for (int i = query.minimum; i <= query.maximum; ++i) {
                v4l2_querymenu menu {};
                menu.id = query.id;
                menu.index = i;
                if (ioctl(fd, VIDIOC_QUERYMENU, &menu) >= 0)
                    entries.append(option(i, QString::fromUtf8(reinterpret_cast<char *>(menu.name))));
            }
            row["kind"] = entries.isEmpty() ? "read" : "menu";
            row["options"] = entries;
            if (entries.isEmpty())
                row["enabled"] = false;
        }
    }
    int value = 0;
    if (get(fd, control, value) < 0)
        return {};
    row["value"] = value;
    // The owner confirmed the field-of-view default for this C200.
    if (key == "fov")
        row["defaultValue"] = 78;
    // AnkerWork's image reset explicitly clears horizontal mirroring.
    else if (key == "horizontal_flip")
        row["defaultValue"] = 0;
    if (row.value("kind") == "menu") {
        const auto options = row.value("options").toList();
        const bool currentIsSelectable = std::any_of(options.begin(), options.end(), [value](const auto &entry) {
            return entry.toMap().value("value").toInt() == value;
        });
        if (!currentIsSelectable)
            row["enabled"] = false;
    }
    return row;
}

Snapshot readFd(int fd, const QString &path) {
    Snapshot result {path, {}, 0};
    size_t count = 0;
    const auto *controls = c200_all_controls(&count);
    for (size_t i = 0; i < count; ++i) {
        const auto row = describe(fd, controls[i]);
        if (!row.isEmpty())
            result.controls.append(row);
    }
    if (result.controls.isEmpty())
        result.error = EIO;
    return result;
}

void mergeControl(Snapshot &snapshot, const QString &key, const QVariantMap &row) {
    auto &controls = snapshot.controls;
    const auto existing = std::find_if(controls.begin(), controls.end(), [&key](const QVariant &entry) {
        return entry.toMap().value("key").toString() == key;
    });
    if (existing == controls.end()) {
        if (!row.isEmpty())
            controls.append(row);
    } else if (row.isEmpty()) {
        controls.erase(existing);
    } else {
        *existing = row;
    }
}

Snapshot readEditedControls(int fd, const Snapshot &previous, const QString &key, const QVariantMap &row) {
    if (row.isEmpty())
        return readFd(fd, previous.path);

    Snapshot updated = previous;
    mergeControl(updated, key, row);
    // These standard controls have a direct mode or preset dependency on the C200.
    static const QMap<QString, QString> dependents {
        {"white_balance_automatic", "white_balance_temperature"},
        {"focus_automatic_continuous", "focus_absolute"},
        {"auto_exposure", "exposure_time_absolute"},
        {"fov", "zoom_absolute"},
    };
    if (row.value("updatesControls").toBool()) {
        size_t count = 0;
        const auto *controls = c200_all_controls(&count);
        for (size_t i = 0; i < count; ++i) {
            if (controls[i].kind >= C200_CONTROL_KIND_V4L2_BOOL && key != controls[i].name)
                mergeControl(updated, QString::fromLatin1(controls[i].name), describe(fd, controls[i]));
        }
    } else if (const auto dependent = dependents.value(key); !dependent.isEmpty()) {
        mergeControl(updated, dependent, describe(fd, *c200_find_control(dependent.toUtf8().constData())));
    }
    return updated;
}

}

bool accepts(const QVariantMap &row, int value) {
    if (!row.value("enabled").toBool())
        return false;
    const auto kind = row.value("kind").toString();
    if (kind == "toggle")
        return value == 0 || value == 1;
    if (kind == "menu") {
        for (const auto &entry : row.value("options").toList())
            if (entry.toMap().value("value").toInt() == value)
                return true;
        return false;
    }
    if (kind != "slider")
        return false;
    const int minimum = row.value("minimum").toInt();
    const int maximum = row.value("maximum").toInt();
    const int step = row.value("step").toInt();
    return step > 0 && value >= minimum && value <= maximum && (value - minimum) % step == 0;
}

Snapshot read() {
    const QString path = cameraPath();
    if (path.isEmpty())
        return {{}, {}, ENODEV};
    const File file {open(QFile::encodeName(path).constData(), O_RDWR | O_CLOEXEC | O_NONBLOCK)};
    if (file.fd < 0)
        return {path, {}, errno};
    if (const int error = verify(file.fd))
        return {path, {}, error};
    auto snapshot = readFd(file.fd, path);
    // The fresh descriptor has no buffers to release. The kernel reports
    // EBUSY here when an application already owns the capture queue.
    v4l2_requestbuffers buffers {};
    buffers.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    buffers.memory = V4L2_MEMORY_MMAP;
    snapshot.captureBusy = ioctl(file.fd, VIDIOC_REQBUFS, &buffers) < 0 && errno == EBUSY;
    return snapshot;
}

Result write(const Snapshot &expected, const QString &key, int value) {
    Result result;
    const auto *control = c200_find_control(key.toUtf8().constData());
    const QString path = cameraPath();
    if (!control || path.isEmpty() || path != expected.path) {
        result.error = ENODEV;
        result.snapshot = read();
        return result;
    }
    const File file {open(QFile::encodeName(path).constData(), O_RDWR | O_CLOEXEC | O_NONBLOCK)};
    result.error = file.fd < 0 ? errno : verify(file.fd);
    if (result.error) {
        result.snapshot = {path, {}, result.error};
        return result;
    }
    const auto row = describe(file.fd, *control);
    const int before = row.value("value").toInt();
    if (!accepts(row, value)) {
        result.error = EINVAL;
        result.snapshot = readEditedControls(file.fd, expected, key, row);
        return result;
    }

    const auto zoomBefore = key == "fov" ? readZoom(file.fd) : std::nullopt;
    if (before != value && set(file.fd, *control, value) < 0)
        result.error = errno;

    const auto after = before == value ? row : describe(file.fd, *control);
    result.snapshot = readEditedControls(file.fd, expected, key, after);
    const auto verified = after.value("value");
    if (verified.isValid() && !result.error) {
        result.confirmed = true;
        result.change = {key, before, verified.toInt()};
        if (zoomBefore) {
            if (const auto zoomAfter = readZoom(file.fd))
                result.change.zoom = ZoomChange{*zoomBefore, *zoomAfter};
        }
    }
    if (!result.error && (!verified.isValid() || verified.toInt() != value))
        result.error = EIO;
    return result;
}

Result replay(const Snapshot &expected, const QList<Change> &steps, bool reverse, bool captureActive) {
    Result result;
    if (!captureActive && std::any_of(steps.cbegin(), steps.cend(), [](const Change &step) {
        return requiresCapture(step.key);
    })) {
        result.error = EBUSY;
        result.snapshot = expected;
        return result;
    }
    const QString path = cameraPath();
    if (path.isEmpty() || path != expected.path) {
        result.error = ENODEV;
        result.snapshot = read();
        return result;
    }
    const File file {open(QFile::encodeName(path).constData(), O_RDWR | O_CLOEXEC | O_NONBLOCK)};
    result.error = file.fd < 0 ? errno : verify(file.fd);
    if (result.error) {
        result.snapshot = {path, {}, result.error};
        return result;
    }

    auto apply = [&](const Change &step, QList<Change> *applied) {
        const auto *control = c200_find_control(step.key.toUtf8().constData());
        if (!control)
            return EINVAL;
        const auto row = describe(file.fd, *control);
        if (!accepts(row, step.after) || row.value("value").toInt() != step.before)
            return EAGAIN;
        if (step.zoom && readZoom(file.fd) != step.zoom->before)
            return EAGAIN;
        if (step.before != step.after && set(file.fd, *control, step.after) < 0)
            return errno;

        Change actual {step.key, step.before, step.before};
        const bool readBack = get(file.fd, *control, actual.after) >= 0;
        int error = readBack ? (actual.after == step.after ? 0 : EIO) : errno;
        if (!readBack)
            result.historyInvalid = true;

        // A preset changes zoom. Restore custom zoom only after applying the preset.
        if (step.zoom) {
            const auto *zoom = c200_find_control("zoom_absolute");
            auto zoomAfter = readZoom(file.fd);
            if (!error && zoomAfter && *zoomAfter != step.zoom->after) {
                if (set(file.fd, *zoom, step.zoom->after) < 0)
                    error = errno;
                zoomAfter = readZoom(file.fd);
            }
            if (!zoomAfter)
                result.historyInvalid = true;
            else
                actual.zoom = ZoomChange{step.zoom->before, *zoomAfter};
            if (!error && zoomAfter != step.zoom->after)
                error = EIO;
        }
        if (applied && actual.changed())
            applied->append(actual);
        return error;
    };

    // Replay a batch in order, restoring completed steps if a later step fails.
    QList<Change> applied;
    for (qsizetype i = 0; i < steps.size(); ++i) {
        auto step = steps.at(reverse ? steps.size() - i - 1 : i);
        if (reverse)
            step.reverse();
        result.error = apply(step, &applied);
        if (result.error)
            break;
    }
    if (result.error) {
        result.historyInvalid |= result.error == EAGAIN;
        for (auto it = applied.crbegin(); it != applied.crend(); ++it) {
            auto rollback = *it;
            rollback.reverse();
            if (apply(rollback, nullptr))
                result.historyInvalid = true;
        }
    }
    result.confirmed = result.error == 0;
    result.snapshot = readFd(file.fd, path);
    return result;
}

Result restoreDefaults(const Snapshot &expected, bool captureActive) {
    Result result;
    const QString path = cameraPath();
    if (path.isEmpty() || path != expected.path) {
        result.error = ENODEV;
        result.snapshot = read();
        return result;
    }
    const File file {open(QFile::encodeName(path).constData(), O_RDWR | O_CLOEXEC | O_NONBLOCK)};
    result.error = file.fd < 0 ? errno : verify(file.fd);
    if (result.error) {
        result.snapshot = {path, {}, result.error};
        return result;
    }

    const auto snapshot = readFd(file.fd, path);
    auto query = [&](const QString &key) {
        const auto *control = c200_find_control(key.toUtf8().constData());
        return control ? describe(file.fd, *control) : QVariantMap {};
    };
    auto update = [&](const QString &key, int value) {
        const auto *control = c200_find_control(key.toUtf8().constData());
        return control && set(file.fd, *control, value) == 0;
    };
    return applyReportedDefaults(snapshot.controls, captureActive, query, update, [&] { return readFd(file.fd, path); });
}

}
