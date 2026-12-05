#pragma once

#include "device.h"

#include <QCamera>
#include <QEventLoopLocker>
#include <QFutureWatcher>
#include <QMediaCaptureSession>
#include <QMediaDevices>
#include <QPointer>
#include <QVideoSink>
#include <QTimer>
#include <memory>

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList controls READ controls NOTIFY controlsChanged)
    Q_PROPERTY(QStringList controlKeys READ controlKeys NOTIFY keysChanged)
    Q_PROPERTY(QString cameraPath READ cameraPath NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QStringList unverifiedDefaults READ unverifiedDefaults NOTIFY changed)
    Q_PROPERTY(QStringList failedDefaults READ failedDefaults NOTIFY changed)
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool editing READ editing NOTIFY changed)
    Q_PROPERTY(QStringList pendingControls READ pendingControls NOTIFY changed)
    Q_PROPERTY(bool preview READ preview NOTIFY changed)
    Q_PROPERTY(bool captureActive READ captureActive NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
    Q_PROPERTY(QString previewMessage READ previewMessage NOTIFY changed)
    Q_PROPERTY(bool previewFailed READ previewFailed NOTIFY changed)

public:
    enum class Mode { Interactive, Screenshot };
    explicit Backend(Mode mode = Mode::Interactive, QObject *parent = nullptr);
    ~Backend() override;

    QVariantList controls() const { return m_snapshot.controls; }
    QStringList controlKeys() const;
    QString cameraPath() const { return m_snapshot.path; }
    QString status() const;
    QStringList unverifiedDefaults() const;
    QStringList failedDefaults() const;
    bool available() const { return !m_snapshot.controls.isEmpty(); }
    bool busy() const { return m_busy || !m_pendingEdits.isEmpty(); }
    bool editing() const { return m_busy ? m_operation == Operation::Edit : !m_pendingEdits.isEmpty(); }
    QStringList pendingControls() const;
    bool preview() const { return m_previewState == PreviewState::Live; }
    bool captureActive() const { return preview() || m_previewState == PreviewState::Busy; }
    bool canUndo() const { return canReplay(m_undo); }
    bool canRedo() const { return canReplay(m_redo); }
    QString previewMessage() const;
    bool previewFailed() const {
        return m_previewState == PreviewState::Busy || m_previewState == PreviewState::Failed;
    }

    Q_INVOKABLE void setControl(const QString &key, int value);
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void retryPreview();
    Q_INVOKABLE void restoreDefaults();
    Q_INVOKABLE void attachPreview(QVideoSink *sink);
    Q_INVOKABLE void retranslate();

signals:
    void changed();
    void controlsChanged();
    void keysChanged();

private:
    enum class Operation { Read, Edit, Undo, Redo, Reset };
    struct EditRequest { QString key; int value; };
    enum class Status { Opening, Ready, NoCamera, AccessDenied, ReadFailed, WriteFailed, HistoryInvalid,
                        DefaultsRestored, DefaultsPartiallyRestored };
    enum class PreviewState { Idle, Starting, Live, Busy, Failed };
    void refresh();
    void startNextEdit();
    void startPreview();
    void previewError();
    bool canReplay(const QList<QList<device::Change>> &history) const;
    void replayLast(bool reverse);
    void start(QFuture<device::Result> future, Operation operation);
    void completed();
    void publish(device::Snapshot snapshot);
    void updateCamera();
    void stopPreview();
    void setStatus(Status status);

    const Mode m_mode;
    device::Snapshot m_snapshot;
    QList<EditRequest> m_pendingEdits;
    QString m_editingKey;
    QList<QList<device::Change>> m_undo;
    QList<QList<device::Change>> m_redo;
    QFutureWatcher<device::Result> m_worker;
    std::unique_ptr<QEventLoopLocker> m_job;
    QMediaDevices m_devices;
    std::unique_ptr<QMediaCaptureSession> m_session;
    std::unique_ptr<QCamera> m_camera;
    QPointer<QVideoSink> m_sink;
    Operation m_operation = Operation::Read;
    Status m_status = Status::Opening;
    bool m_busy = false;
    bool m_refreshPending = false;
    PreviewState m_previewState = PreviewState::Idle;
    QTimer m_previewDeadline;
    QStringList m_unverifiedDefaults;
    QStringList m_failedDefaults;
};
