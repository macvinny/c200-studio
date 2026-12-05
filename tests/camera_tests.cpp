#include <QElapsedTimer>
#include <QFileInfo>
#include <QScopeGuard>
#include <QtTest>

#include <cerrno>

#include "backend.h"

namespace {

QVariantMap slider(const QString &key, int value, int reportedDefault) {
    return {{"key", key}, {"kind", "slider"}, {"enabled", true},
            {"minimum", 0}, {"maximum", 10000}, {"step", 1},
            {"value", value}, {"defaultValue", reportedDefault}};
}

QVariantMap toggle(const QString &key, int value, int reportedDefault) {
    return {{"key", key}, {"kind", "toggle"}, {"enabled", true},
            {"value", value}, {"defaultValue", reportedDefault}};
}

class ResetCamera {
public:
    QMap<QString, QVariantMap> controls;
    QMap<QString, QMap<QString, int>> sideEffects;
    QMap<QString, int> readBackOverrides;
    QStringList operations;
    bool captureActive = true;

    device::Result reset() {
        const auto snapshot = [this] {
            QVariantList rows;
            for (const auto &control : controls)
                rows.append(control);
            return device::Snapshot {QString("fake-camera"), rows};
        };
        operations.clear();
        return device::applyReportedDefaults(snapshot().controls, captureActive,
            [this](const QString &key) { return controls.value(key); },
            [this](const QString &key, int value) {
                operations.append(key + "=" + QString::number(value));
                controls[key]["value"] = value;
                const auto effects = sideEffects.value(key);
                for (auto it = effects.cbegin(); it != effects.cend(); ++it)
                    controls[it.key()]["value"] = it.value();
                return true;
            },
            [this, &snapshot] {
                operations.append("readback");
                for (auto it = readBackOverrides.cbegin(); it != readBackOverrides.cend(); ++it)
                    controls[it.key()]["value"] = it.value();
                return snapshot();
            });
    }
};

QVariantMap fieldOfView(int value) {
    return {{"key", "fov"}, {"kind", "menu"}, {"enabled", true}, {"value", value},
            {"defaultValue", 78}, {"options", QVariantList{QVariantMap{{"value", 65}},
                                                         QVariantMap{{"value", 78}}}}};
}

}

class CameraTests : public QObject {
    Q_OBJECT

    static QVariantMap controlOf(const Backend &backend, const QString &key) {
        for (const auto &entry : backend.controls()) {
            const auto row = entry.toMap();
            if (row.value("key").toString() == key)
                return row;
        }
        return {};
    }

    static int valueOf(const Backend &backend, const QString &key) {
        return controlOf(backend, key).value("value", -1).toInt();
    }

    static void checkCameraControl(const device::Snapshot &snapshot, const QVariantMap &row) {
        const QString key = row.value("key").toString();
        const int original = row.value("value").toInt();
        const int step = row.value("step", 1).toInt();
        const int target = row.value("kind") == "toggle" ? 1 - original
            : (device::accepts(row, original + step) ? original + step : original - step);
        QVERIFY2(device::accepts(row, target), qPrintable(key));

        const auto edited = device::write(snapshot, key, target);
        if (!edited.error && target == 0) {
            const QString dependent = key == "white_balance_automatic" ? "white_balance_temperature"
                                    : key == "focus_automatic_continuous" ? "focus_absolute" : QString{};
            if (!dependent.isEmpty()) {
                for (const auto &entry : edited.snapshot.controls) {
                    const auto manual = entry.toMap();
                    if (manual.value("key").toString() == dependent && manual.value("enabled").toBool())
                        checkCameraControl(edited.snapshot, manual);
                }
            }
        }
        if (edited.change.changed()) {
            const auto restored = device::replay(edited.snapshot, {edited.change}, true, true);
            QVERIFY2(restored.confirmed, qPrintable(key));
        }
        QVERIFY2(!edited.error, qPrintable(key + ": " + QString::number(edited.error)));
        QCOMPARE(edited.change.after, target);
    }

private slots:
    void resetLeavesAutomaticValuesWithTheCamera() {
        ResetCamera camera;
        camera.controls = {
            {"white_balance_temperature", slider("white_balance_temperature", 5000, 4500)},
            {"white_balance_automatic", toggle("white_balance_automatic", 0, 1)},
            {"focus_absolute", slider("focus_absolute", 500, 300)},
            {"focus_automatic_continuous", toggle("focus_automatic_continuous", 0, 1)},
            {"exposure_time_absolute", slider("exposure_time_absolute", 180, 156)},
            {"auto_exposure", {{"key", "auto_exposure"}, {"kind", "menu"}, {"enabled", false},
                               {"value", 0}, {"defaultValue", 0},
                               {"options", QVariantList{QVariantMap{{"value", 1}}}}}},
        };

        const auto result = camera.reset();
        QVERIFY(result.failedDefaults.isEmpty());
        QCOMPARE(camera.operations, QStringList({"focus_automatic_continuous=1",
                                                 "white_balance_automatic=1", "readback"}));
        QCOMPARE(camera.controls["white_balance_temperature"]["value"].toInt(), 5000);
        QCOMPARE(camera.controls["focus_absolute"]["value"].toInt(), 500);
        QCOMPARE(camera.controls["exposure_time_absolute"]["value"].toInt(), 180);
    }

    void resetUsesTheReportedManualModeAndValue() {
        ResetCamera camera;
        camera.controls = {
            {"white_balance_automatic", toggle("white_balance_automatic", 1, 0)},
            {"white_balance_temperature", slider("white_balance_temperature", 5000, 4950)},
            {"zoom_absolute", slider("zoom_absolute", 250, 140)},
        };
        const auto result = camera.reset();
        QVERIFY(result.failedDefaults.isEmpty());
        QCOMPARE(camera.operations, QStringList({"white_balance_automatic=0",
                                                 "white_balance_temperature=4950", "zoom_absolute=140", "readback"}));
    }

    void resetPreservesExposureWhenTheDriverCannotRestoreItsMode() {
        ResetCamera camera;
        camera.controls = {
            {"auto_exposure", {{"key", "auto_exposure"}, {"kind", "menu"}, {"enabled", true},
                               {"value", 1}, {"defaultValue", 0},
                               {"options", QVariantList{QVariantMap{{"value", 1}}}}}},
            {"exposure_time_absolute", slider("exposure_time_absolute", 180, 156)},
        };
        const auto result = camera.reset();
        QCOMPARE(result.failedDefaults, QStringList({"auto_exposure"}));
        QCOMPARE(camera.operations, QStringList({"readback"}));
        QCOMPARE(camera.controls["exposure_time_absolute"]["value"].toInt(), 180);
    }

    void resetUsesPresetZoomAndPreservesUnknownDefaults() {
        ResetCamera camera;
        camera.controls = {
            {"brightness", slider("brightness", 65, 52)},
            {"fov", fieldOfView(65)},
            {"horizontal_flip", toggle("horizontal_flip", 1, 0)},
            {"zoom_absolute", slider("zoom_absolute", 100, 100)},
            {"vertical_screen", {{"key", "vertical_screen"}, {"kind", "toggle"}, {"enabled", true}, {"value", 1}}},
        };
        camera.sideEffects["fov"] = {{"zoom_absolute", 175}};
        const auto result = camera.reset();
        QCOMPARE(result.unverifiedDefaults, QStringList({"vertical_screen"}));
        QVERIFY(result.failedDefaults.isEmpty());
        QCOMPARE(camera.operations, QStringList({"brightness=52", "horizontal_flip=0", "fov=78", "readback"}));
        QCOMPARE(camera.controls["vertical_screen"]["value"].toInt(), 1);
        QCOMPARE(camera.controls["zoom_absolute"]["value"].toInt(), 175);
        QCOMPARE(result.changes.size(), 3);
        const auto &preset = result.changes.constLast();
        QVERIFY(preset.zoom);
        QCOMPARE(preset.zoom->before, 100);
        QCOMPARE(preset.zoom->after, 175);

        camera.controls["zoom_absolute"]["value"] = 220;
        const auto reapply = camera.reset();
        QCOMPARE(camera.operations, QStringList({"fov=78", "readback"}));
        QCOMPARE(reapply.changes.size(), 1);
        QCOMPARE(camera.controls["zoom_absolute"]["value"].toInt(), 175);
    }

    void resetReportsValuesThatChangedBeforeFinalReadback() {
        ResetCamera camera;
        camera.controls = {
            {"brightness", slider("brightness", 65, 50)},
            {"fov", fieldOfView(65)},
            {"gamma", slider("gamma", 500, 400)},
            {"zoom_absolute", slider("zoom_absolute", 100, 100)},
        };
        camera.sideEffects["gamma"] = {{"brightness", 55}};
        camera.sideEffects["fov"] = {{"zoom_absolute", 175}};
        camera.readBackOverrides["zoom_absolute"] = 100;

        const auto result = camera.reset();
        QCOMPARE(camera.operations, QStringList({"brightness=50", "gamma=400", "fov=78", "readback"}));
        QCOMPARE(result.failedDefaults, QStringList({"brightness", "zoom_absolute"}));
        QVERIFY(result.historyInvalid);
        QVERIFY(result.changes.isEmpty());
    }

    void mirrorRequiresCaptureForResetAndReplay() {
        ResetCamera camera;
        camera.captureActive = false;
        camera.controls = {{"horizontal_flip", toggle("horizontal_flip", 1, 0)}};
        const auto result = camera.reset();
        QCOMPARE(camera.operations, QStringList({"readback"}));
        QCOMPARE(result.failedDefaults, QStringList({"horizontal_flip"}));

        const QList<device::Change> batch {{"brightness", 50, 51}, {"horizontal_flip", 0, 1}};
        for (bool reverse : {false, true}) {
            const auto blocked = device::replay(result.snapshot, batch, reverse, false);
            QCOMPARE(blocked.error, EBUSY);
            QVERIFY(!blocked.historyInvalid);
        }
    }

    void realCameraPreview() {
        if (!qEnvironmentVariableIsSet("C200_STUDIO_TEST_CAMERA"))
            QSKIP("Real camera preview is an explicit hardware test.");
        QVideoSink sink;
        Backend backend;
        QTRY_VERIFY_WITH_TIMEOUT(backend.available(), 10000);
        QVERIFY(valueOf(backend, "brightness") >= 0);
        QSignalSpy frames(&sink, &QVideoSink::videoFrameChanged);
        backend.attachPreview(&sink);
        QTRY_VERIFY_WITH_TIMEOUT(sink.videoFrame().isValid(), 10000);
        QVERIFY(frames.count() > 0);
        QVERIFY(backend.preview());

        const auto keys = backend.controlKeys();
        QCOMPARE(keys.size(), backend.controls().size());
        for (const auto &entry : backend.controls())
            QVERIFY(keys.contains(entry.toMap().value("key").toString()));
    }

    void busyCameraCanBeRetried() {
        if (!qEnvironmentVariableIsSet("C200_STUDIO_TEST_CAMERA"))
            QSKIP("Real camera preview is an explicit hardware test.");
        const auto snapshot = device::read();
        const QString path = QFileInfo(snapshot.path).canonicalFilePath();
        QCameraDevice device;
        for (const auto &entry : QMediaDevices::videoInputs()) {
            if (QFileInfo(QString::fromUtf8(entry.id())).canonicalFilePath() == path)
                device = entry;
        }
        QVERIFY(!device.isNull());
        auto owner = std::make_unique<QCamera>(device);
        QVideoSink ownedFrames;
        QMediaCaptureSession session;
        session.setCamera(owner.get());
        session.setVideoSink(&ownedFrames);
        owner->start();
        QTRY_VERIFY_WITH_TIMEOUT(ownedFrames.videoFrame().isValid(), 10000);

        QVideoSink sink;
        Backend backend;
        backend.attachPreview(&sink);
        QTRY_VERIFY_WITH_TIMEOUT(backend.previewFailed(), 10000);
        QVERIFY(!backend.preview());
        QCOMPARE(backend.previewMessage(), QString("Another app is using the camera. Close it and try again."));
        backend.setControl("brightness", -1);
        QTRY_VERIFY(!backend.busy());
        const QString rejectedWrite = "The camera could not confirm this change.";
        QCOMPARE(backend.status(), rejectedWrite);

        owner->stop();
        session.setCamera(nullptr);
        owner.reset();
        backend.retryPreview();
        QTRY_VERIFY_WITH_TIMEOUT(backend.preview() && sink.videoFrame().isValid(), 10000);
        QCOMPARE(backend.status(), rejectedWrite);
    }

    void defaultsAreReadWithoutResettingTheCamera() {
        if (!qEnvironmentVariableIsSet("C200_STUDIO_TEST_CAMERA"))
            QSKIP("Reading real defaults is an explicit hardware test.");
        const auto snapshot = device::read();
        QVERIFY(!snapshot.controls.isEmpty());
        QMap<QString, QVariantMap> controls;
        for (const auto &entry : snapshot.controls) {
            const auto control = entry.toMap();
            controls[control.value("key").toString()] = control;
        }
        QCOMPARE(controls.value("brightness").value("defaultValue").toInt(), 50);
        QCOMPARE(controls.value("horizontal_flip").value("defaultValue").toInt(), 0);
        QCOMPARE(controls.value("fov").value("defaultValue").toInt(), 78);
        QVERIFY(!controls.contains("hdr"));
        QVERIFY(!controls.contains("hue"));
        QVERIFY(!controls.contains("anti_flicker"));
    }

    void screenshotsKeepTheCameraReadOnly() {
        if (!qEnvironmentVariableIsSet("C200_STUDIO_TEST_CAMERA"))
            QSKIP("Reading a real camera is an explicit hardware test.");
        Backend backend(Backend::Mode::Screenshot);
        QVideoSink sink;
        backend.attachPreview(&sink);
        QTRY_VERIFY(backend.available());
        QVERIFY(!backend.previewMessage().isEmpty());
        QVERIFY(!sink.videoFrame().isValid());
        // An adapter with no camera permissions would never have produced settings.
        const int brightness = valueOf(backend, "brightness");
        QVERIFY(brightness >= 0);
        backend.setControl("brightness", brightness);
        QVERIFY(!backend.busy());
    }

    void realCameraStandardAndMirrorControlsAreWritable() {
        if (!qEnvironmentVariableIsSet("C200_STUDIO_TEST_WRITE"))
            QSKIP("Writing camera controls requires an explicit hardware test.");

        QVideoSink sink;
        Backend backend;
        QTRY_VERIFY(backend.available());
        backend.attachPreview(&sink);
        QTRY_VERIFY(backend.preview());

        const auto snapshot = device::read();
        QVERIFY(!snapshot.controls.isEmpty());
        for (const auto &entry : snapshot.controls) {
            const auto row = entry.toMap();
            const QString key = row.value("key").toString();
            if (!row.value("enabled").toBool() || row.value("kind") == "menu")
                continue;
            checkCameraControl(snapshot, row);
        }

        const auto frequency = device::write(snapshot, "power_line_frequency", 2);
        if (frequency.change.changed()) {
            const auto restored = device::replay(frequency.snapshot, {frequency.change}, true, true);
            QVERIFY(restored.confirmed);
        }
        QCOMPARE(frequency.error, 0);
        QCOMPARE(frequency.change.after, 2);
    }

    void realCameraEditAndUndo() {
        if (!qEnvironmentVariableIsSet("C200_STUDIO_TEST_WRITE"))
            QSKIP("Writing a camera control requires an explicit hardware test.");
        QVideoSink sink;
        Backend backend;
        QTRY_VERIFY_WITH_TIMEOUT(backend.available(), 10000);
        const auto snapshot = device::read();
        const int initial = valueOf(backend, "brightness");
        QVERIFY(initial >= 0 && initial <= 100);
        const int temporary = initial == 100 ? 99 : initial + 1;
        const auto restore = qScopeGuard([&] {
            if (valueOf(backend, "brightness") != initial || backend.busy())
                device::write(snapshot, "brightness", initial);
        });
        backend.attachPreview(&sink);
        QTRY_VERIFY_WITH_TIMEOUT(sink.videoFrame().isValid(), 10000);
        backend.setControl("brightness", temporary);
        QTRY_VERIFY(backend.canUndo());
        QCOMPARE(valueOf(backend, "brightness"), temporary);
        backend.undo();
        QTRY_VERIFY(backend.canRedo());
        QCOMPARE(valueOf(backend, "brightness"), initial);
        backend.redo();
        QTRY_VERIFY(backend.canUndo());
        QCOMPARE(valueOf(backend, "brightness"), temporary);
        backend.undo();
        QTRY_VERIFY(backend.canRedo());
        QCOMPARE(valueOf(backend, "brightness"), initial);
        QVERIFY(sink.videoFrame().isValid());
    }

    void realCameraTogglesKeepPreview() {
        if (!qEnvironmentVariableIsSet("C200_STUDIO_TEST_WRITE"))
            QSKIP("Writing a camera control requires an explicit hardware test.");

        QVideoSink sink;
        Backend backend;
        QTRY_VERIFY(backend.available());
        backend.attachPreview(&sink);
        QTRY_VERIFY(backend.preview());
        const auto snapshot = device::read();
        const int temperature = valueOf(backend, "white_balance_temperature");
        const int autoBalance = valueOf(backend, "white_balance_automatic");
        QVERIFY(autoBalance == 0 || autoBalance == 1);
        const auto restore = qScopeGuard([&] {
            if (valueOf(backend, "white_balance_temperature") != temperature && temperature > 0) {
                device::write(snapshot, "white_balance_automatic", 0);
                device::write(snapshot, "white_balance_temperature", temperature);
                device::write(snapshot, "white_balance_automatic", autoBalance);
            } else if (valueOf(backend, "white_balance_automatic") != autoBalance) {
                device::write(snapshot, "white_balance_automatic", autoBalance);
            }
        });
        QElapsedTimer framesClock;
        framesClock.start();
        qint64 lastFrame = -1;
        qint64 longestGap = 0;
        connect(&sink, &QVideoSink::videoFrameChanged, &backend, [&](const QVideoFrame &frame) {
            if (!frame.isValid())
                return;
            const auto now = framesClock.elapsed();
            if (lastFrame >= 0)
                longestGap = qMax(longestGap, now - lastFrame);
            lastFrame = now;
        });
        QTest::qWait(350);

        QList<qint64> timings;
        for (int target : {1 - autoBalance, autoBalance, 1 - autoBalance, autoBalance}) {
            QSignalSpy update(&backend, &Backend::changed);
            QElapsedTimer edit;
            edit.start();
            backend.setControl("white_balance_automatic", target);
            while (backend.busy())
                QVERIFY(update.wait(5000));
            timings.append(edit.elapsed());
            QCOMPARE(valueOf(backend, "white_balance_automatic"), target);
            const auto temperatureControl = controlOf(backend, "white_balance_temperature");
            QVERIFY(!temperatureControl.isEmpty());
            QCOMPARE(temperatureControl.value("enabled").toBool(), target == 0);
            QVERIFY(backend.preview());
            QTest::qWait(80);
        }
        qInfo() << "White balance toggle latency in ms:" << timings;

        QSignalSpy queued(&backend, &Backend::changed);
        const int brightness = valueOf(backend, "brightness");
        backend.setControl("brightness", brightness);
        backend.setControl("white_balance_automatic", 1 - autoBalance);
        QCOMPARE(backend.pendingControls(), QStringList({"brightness", "white_balance_automatic"}));
        while (backend.busy())
            QVERIFY(queued.wait(5000));
        QCOMPARE(valueOf(backend, "brightness"), brightness);
        QCOMPARE(valueOf(backend, "white_balance_automatic"), 1 - autoBalance);
        QVERIFY(backend.preview());
        QVERIFY(lastFrame > 350);
        qInfo() << "Maximum preview frame gap in ms:" << longestGap;
    }

    void realCameraVendorFov() {
        if (!qEnvironmentVariableIsSet("C200_STUDIO_TEST_WRITE"))
            QSKIP("Writing a camera control requires an explicit hardware test.");
        QVideoSink sink;
        Backend backend;
        QTRY_VERIFY_WITH_TIMEOUT(backend.available(), 10000);
        const auto snapshot = device::read();
        const int initial = valueOf(backend, "fov");
        const int initialZoom = valueOf(backend, "zoom_absolute");
        QVERIFY(initialZoom > 0);
        QVERIFY(initial == 65 || initial == 78 || initial == 95);
        const int temporary = initial == 65 ? 78 : 65;
        const auto restore = qScopeGuard([&] {
            if (valueOf(backend, "fov") != initial || backend.busy())
                device::write(snapshot, "fov", initial);
            if (valueOf(backend, "zoom_absolute") != initialZoom || backend.busy())
                device::write(snapshot, "zoom_absolute", initialZoom);
        });
        backend.attachPreview(&sink);
        QTRY_VERIFY_WITH_TIMEOUT(sink.videoFrame().isValid(), 10000);
        backend.setControl("fov", temporary);
        QTRY_VERIFY(backend.canUndo());
        QCOMPARE(valueOf(backend, "fov"), temporary);
        backend.undo();
        QTRY_VERIFY(backend.canRedo());
        QCOMPARE(valueOf(backend, "fov"), initial);
        QCOMPARE(valueOf(backend, "zoom_absolute"), initialZoom);
        QVERIFY(sink.videoFrame().isValid());
    }

    void realCameraResetKeepsPresetZoom() {
        if (!qEnvironmentVariableIsSet("C200_STUDIO_TEST_RESET"))
            QSKIP("Resetting a camera requires an explicit hardware test.");
        Backend backend;
        QTRY_VERIFY(backend.available());
        const int initialFov = valueOf(backend, "fov");
        const int initialZoom = valueOf(backend, "zoom_absolute");
        const auto restore = qScopeGuard([&] {
            if (backend.canUndo()) {
                backend.undo();
                QTRY_VERIFY(!backend.busy());
            }
        });
        backend.restoreDefaults();
        QTRY_VERIFY(!backend.busy());
        QVERIFY2(backend.failedDefaults().isEmpty(), qPrintable(backend.failedDefaults().join(", ")));
        QCOMPARE(valueOf(backend, "fov"), 78);
        QCOMPARE(valueOf(backend, "zoom_absolute"), 175);
        if (backend.canUndo()) {
            backend.undo();
            QTRY_VERIFY(backend.canRedo());
            QCOMPARE(valueOf(backend, "fov"), initialFov);
            QCOMPARE(valueOf(backend, "zoom_absolute"), initialZoom);
            backend.redo();
            QTRY_VERIFY(backend.canUndo());
            QCOMPARE(valueOf(backend, "fov"), 78);
            QCOMPARE(valueOf(backend, "zoom_absolute"), 175);
        }
    }
};

QTEST_MAIN(CameraTests)
#include "camera_tests.moc"
