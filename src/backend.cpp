#include "backend.h"

#include <QFileInfo>
#include <QTimer>
#include <QtConcurrentRun>

#include <cerrno>
#include <algorithm>

Backend::Backend(Mode mode, QObject *parent) : QObject(parent), m_mode(mode) {
    connect(&m_worker, &QFutureWatcherBase::finished, this, &Backend::completed);
    connect(&m_devices, &QMediaDevices::videoInputsChanged, this, &Backend::updateCamera);
    m_previewDeadline.setSingleShot(true);
    m_previewDeadline.setInterval(5000);
    connect(&m_previewDeadline, &QTimer::timeout, this, &Backend::previewError);
    QTimer::singleShot(0, this, &Backend::refresh);
}

Backend::~Backend() {
    stopPreview();
    if (m_session)
        m_session->setCamera(nullptr);
}

QStringList Backend::controlKeys() const {
    QStringList keys;
    for (const auto &entry : m_snapshot.controls)
        keys.append(entry.toMap().value("key").toString());
    return keys;
}

void Backend::publish(device::Snapshot snapshot) {
    const auto previousKeys = controlKeys();
    const bool controlsDiffer = m_snapshot.controls != snapshot.controls;
    m_snapshot = std::move(snapshot);
    if (controlsDiffer)
        emit controlsChanged();
    if (previousKeys != controlKeys())
        emit keysChanged();
}

QString Backend::status() const {
    switch (m_status) {
    case Status::Opening: return tr("Reading camera settings…");
    case Status::Ready: return {};
    case Status::NoCamera: return tr("Connect a single Anker PowerConf C200.");
    case Status::AccessDenied: return tr("No permission to open the C200.");
    case Status::ReadFailed: return tr("Could not read the camera settings.");
    case Status::WriteFailed: return tr("Couldn’t verify the change on the camera.");
    case Status::HistoryInvalid:
        return tr("Camera settings changed. Undo history cleared.");
    case Status::DefaultsRestored: return tr("Defaults restored.");
    case Status::DefaultsPartiallyRestored: return {};
    }
    return {};
}

QStringList Backend::unverifiedDefaults() const {
    return m_status == Status::DefaultsRestored || m_status == Status::DefaultsPartiallyRestored
        ? m_unverifiedDefaults : QStringList{};
}

QStringList Backend::failedDefaults() const {
    return m_status == Status::DefaultsPartiallyRestored ? m_failedDefaults : QStringList{};
}

QString Backend::previewMessage() const {
    if (m_mode == Mode::Screenshot && available())
        return tr("Live preview is off for this screenshot.");
    switch (m_previewState) {
    case PreviewState::Starting: return tr("Opening the camera…");
    case PreviewState::Busy:
        return tr("Another app is using the camera. Close it and try again.");
    case PreviewState::Failed:
        return tr("Could not start the preview.");
    case PreviewState::Idle:
    case PreviewState::Live:
        return {};
    }
    return {};
}

void Backend::setStatus(Status status) {
    m_status = status;
    emit changed();
}

void Backend::retranslate() {
    emit changed();
}

void Backend::refresh() {
    if (m_busy) {
        m_refreshPending = true;
        return;
    }
    start(QtConcurrent::run([] {
        device::Result result;
        result.snapshot = device::read();
        return result;
    }), Operation::Read);
}

QStringList Backend::pendingControls() const {
    QStringList keys;
    if (!m_editingKey.isEmpty())
        keys.append(m_editingKey);
    for (const auto &edit : m_pendingEdits)
        keys.append(edit.key);
    return keys;
}

void Backend::setControl(const QString &key, int value) {
    if (m_mode == Mode::Screenshot || !available() || (m_busy && !editing())
        || (device::requiresCapture(key) && !captureActive())
        || !controlKeys().contains(key) || pendingControls().contains(key))
        return;
    m_pendingEdits.append({key, value});
    if (!m_busy)
        startNextEdit();
    else
        emit changed();
}

void Backend::startNextEdit() {
    const auto edit = m_pendingEdits.takeFirst();
    m_editingKey = edit.key;
    const auto snapshot = m_snapshot;
    start(QtConcurrent::run([snapshot, edit] {
        return device::write(snapshot, edit.key, edit.value);
    }), Operation::Edit);
}

void Backend::undo() {
    if (canUndo())
        replayLast(true);
}

void Backend::redo() {
    if (canRedo())
        replayLast(false);
}

bool Backend::canReplay(const QList<QList<device::Change>> &history) const {
    if (busy() || !available() || history.isEmpty())
        return false;
    const auto &batch = history.constLast();
    return captureActive() || std::none_of(batch.cbegin(), batch.cend(), [](const device::Change &step) {
        return device::requiresCapture(step.key);
    });
}

void Backend::replayLast(bool reverse) {
    const auto snapshot = m_snapshot;
    const auto steps = (reverse ? m_undo : m_redo).constLast();
    const bool capturing = captureActive();
    start(QtConcurrent::run([snapshot, steps, reverse, capturing] {
        return device::replay(snapshot, steps, reverse, capturing);
    }), reverse ? Operation::Undo : Operation::Redo);
}

void Backend::restoreDefaults() {
    if (m_mode == Mode::Screenshot || busy() || !available())
        return;
    const auto snapshot = m_snapshot;
    const bool capturing = captureActive();
    start(QtConcurrent::run([snapshot, capturing] {
        return device::restoreDefaults(snapshot, capturing);
    }), Operation::Reset);
}

void Backend::start(QFuture<device::Result> future, Operation operation) {
    m_operation = operation;
    m_busy = true;
    m_job = std::make_unique<QEventLoopLocker>();
    m_worker.setFuture(std::move(future));
    emit changed();
}

void Backend::completed() {
    const auto result = m_worker.result();
    const bool sameReadableCamera = m_snapshot.path == result.snapshot.path && !m_snapshot.error;
    if (m_snapshot.path != result.snapshot.path) {
        m_undo.clear();
        m_redo.clear();
        m_pendingEdits.clear();
        stopPreview();
    } else if (result.snapshot.controls.isEmpty()) {
        m_pendingEdits.clear();
        stopPreview();
    }
    m_editingKey.clear();
    publish(result.snapshot);
    m_busy = false;
    if (result.historyInvalid) {
        m_undo.clear();
        m_redo.clear();
    }
    if (m_operation == Operation::Reset && !result.changes.isEmpty()) {
        m_undo.append(result.changes);
        m_redo.clear();
    }
    if (result.confirmed) {
        if (m_operation == Operation::Edit && result.change.changed()) {
            m_undo.append(QList<device::Change>{result.change});
            m_redo.clear();
        } else if (m_operation == Operation::Undo && !m_undo.isEmpty()) {
            m_redo.append(m_undo.takeLast());
        } else if (m_operation == Operation::Redo && !m_redo.isEmpty()) {
            m_undo.append(m_redo.takeLast());
        }
    }
    Status status = Status::Ready;
    if (m_snapshot.error == ENODEV)
        status = Status::NoCamera;
    else if (m_snapshot.error == EACCES || m_snapshot.error == EPERM)
        status = Status::AccessDenied;
    else if (m_snapshot.error)
        status = Status::ReadFailed;
    else if (m_operation == Operation::Reset && !result.error) {
        m_unverifiedDefaults = result.unverifiedDefaults;
        m_failedDefaults = result.failedDefaults;
        status = m_failedDefaults.isEmpty() ? Status::DefaultsRestored : Status::DefaultsPartiallyRestored;
    } else if (result.historyInvalid) {
        status = Status::HistoryInvalid;
    } else if (result.error || (m_operation != Operation::Read && !result.confirmed)) {
        status = Status::WriteFailed;
    } else if (m_operation == Operation::Read && sameReadableCamera) {
        status = m_status;
    }
    m_job.reset();
    setStatus(status);
    if (available() && m_previewState == PreviewState::Idle)
        startPreview();
    if (m_refreshPending) {
        m_refreshPending = false;
        refresh();
    } else if (!m_pendingEdits.isEmpty() && !m_busy) {
        startNextEdit();
    }
}

void Backend::updateCamera() {
    if (m_camera) {
        const auto inputs = QMediaDevices::videoInputs();
        if (std::none_of(inputs.begin(), inputs.end(), [this](const QCameraDevice &entry) {
            return entry.id() == m_camera->cameraDevice().id();
        })) {
            stopPreview();
        }
    }
    if (previewFailed())
        stopPreview();
    refresh();
}

void Backend::attachPreview(QVideoSink *sink) {
    if (m_sink == sink)
        return;
    if (m_sink)
        disconnect(m_sink, nullptr, this, nullptr);
    m_sink = sink;
    if (m_session)
        m_session->setVideoSink(sink);
    if (!sink)
        return;
    connect(sink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &frame) {
        if (frame.isValid() && m_previewState == PreviewState::Starting) {
            m_previewDeadline.stop();
            m_previewState = PreviewState::Live;
            emit changed();
        }
    });
    QTimer::singleShot(0, this, &Backend::startPreview);
}

void Backend::stopPreview() {
    m_previewDeadline.stop();
    m_previewState = PreviewState::Idle;
    if (m_camera) {
        m_camera->stop();
        m_session->setCamera(nullptr);
        m_camera.reset();
    }
    if (m_sink)
        m_sink->setVideoFrame({});
}

void Backend::previewError() {
    if (m_previewState != PreviewState::Starting && m_previewState != PreviewState::Live)
        return;
    stopPreview();
    m_previewState = PreviewState::Failed;
    emit changed();
}

void Backend::retryPreview() {
    if (!previewFailed() || busy())
        return;
    stopPreview();
    refresh();
}

void Backend::startPreview() {
    if (m_mode == Mode::Screenshot || !available() || !m_sink || m_previewState != PreviewState::Idle)
        return;
    if (m_snapshot.captureBusy) {
        m_previewState = PreviewState::Busy;
        emit changed();
        return;
    }
    const QString path = QFileInfo(m_snapshot.path).canonicalFilePath();
    QCameraDevice selected;
    for (const auto &entry : QMediaDevices::videoInputs()) {
        if (!path.isEmpty() && QFileInfo(QString::fromUtf8(entry.id())).canonicalFilePath() == path) {
            selected = entry;
            break;
        }
    }
    if (selected.isNull()) {
        m_previewState = PreviewState::Failed;
        emit changed();
        return;
    }
    if (!m_session)
        m_session = std::make_unique<QMediaCaptureSession>();
    m_session->setCamera(nullptr);
    m_camera = std::make_unique<QCamera>(selected);
    for (const auto &format : selected.videoFormats()) {
        if (format.resolution() == QSize(1280, 720) && format.maxFrameRate() >= 29) {
            m_camera->setCameraFormat(format);
            break;
        }
    }
    m_session->setCamera(m_camera.get());
    m_session->setVideoSink(m_sink);
    connect(m_camera.get(), &QCamera::errorOccurred, this, [this, camera = QPointer<QCamera>(m_camera.get())] {
        if (camera && camera == m_camera.get())
            previewError();
    }, Qt::QueuedConnection);
    m_previewState = PreviewState::Starting;
    m_previewDeadline.start();
    emit changed();
    m_camera->start();
}
