#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QVideoSink>
#include <QtTest>

#include "theme.h"
#include "translator.h"

namespace {

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

} // namespace

class WindowBackend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList controls READ controls NOTIFY changed)
    Q_PROPERTY(QStringList controlKeys READ controlKeys CONSTANT)
    Q_PROPERTY(QString status MEMBER status NOTIFY changed)
    Q_PROPERTY(QStringList unverifiedDefaults MEMBER unverifiedDefaults NOTIFY changed)
    Q_PROPERTY(QStringList failedDefaults MEMBER failedDefaults NOTIFY changed)
    Q_PROPERTY(QString previewMessage MEMBER status NOTIFY changed)
    Q_PROPERTY(bool available MEMBER available CONSTANT)
    Q_PROPERTY(bool busy MEMBER busy NOTIFY changed)
    Q_PROPERTY(bool editing MEMBER editing NOTIFY changed)
    Q_PROPERTY(QStringList pendingControls MEMBER pendingControls NOTIFY changed)
    Q_PROPERTY(bool preview MEMBER preview CONSTANT)
    Q_PROPERTY(bool captureActive MEMBER captureActive NOTIFY changed)
    Q_PROPERTY(bool previewFailed MEMBER idleFlag CONSTANT)
    Q_PROPERTY(bool canUndo MEMBER canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo MEMBER canRedo NOTIFY changed)

public:
    QVariantList controls() const {
        QVariantList options;
        for (int degree : {65, 78, 95})
            options.append(QVariantMap {{"value", degree}, {"label", QString("%1°").arg(degree)}});
        return {QVariantMap {{"key", "fov"}, {"kind", "menu"}, {"enabled", true},
                             {"value", fov}, {"options", options}},
                QVariantMap {{"key", "brightness"}, {"kind", "slider"}, {"enabled", true},
                             {"value", brightness}, {"minimum", 0}, {"maximum", 100}, {"step", 1}},
                QVariantMap {{"key", "white_balance_automatic"}, {"kind", "toggle"}, {"enabled", true},
                             {"value", autoBalance}},
                QVariantMap {{"key", "white_balance_temperature"}, {"kind", "slider"}, {"enabled", !autoBalance},
                             {"value", 4500}, {"minimum", 2000}, {"maximum", 8000}, {"step", 1}},
                QVariantMap {{"key", "horizontal_flip"}, {"kind", "toggle"}, {"enabled", true}, {"value", 0}},
                QVariantMap {{"key", "power_line_frequency"}, {"kind", "menu"}, {"enabled", true},
                             {"value", frequency}, {"options", QVariantList{
                                 QVariantMap{{"value", 0}, {"label", "Disabled"}},
                                 QVariantMap{{"value", 1}, {"label", "50 Hz"}},
                                 QVariantMap{{"value", 2}, {"label", "60 Hz"}}}}},
                QVariantMap {{"key", "pan_absolute"}, {"kind", "slider"}, {"enabled", true},
                             {"value", pan}, {"minimum", -36000}, {"maximum", 36000}, {"step", 3600}},
                QVariantMap {{"key", "focus_absolute"}, {"kind", "slider"}, {"enabled", false}}};
    }
    QStringList controlKeys() const {
        QStringList keys;
        for (const auto &entry : controls())
            keys.append(entry.toMap().value("key").toString());
        return keys;
    }
    Q_INVOKABLE void setControl(const QString &key, int value) {
        if (key == "brightness")
            brightness = value;
        else if (key == "pan_absolute")
            pan = value;
        else if (key == "power_line_frequency") {
            frequency = value;
            emit changed();
            return;
        }
        else if (key == "white_balance_automatic") {
            autoBalance = value;
            emit changed();
            return;
        } else
            fov = value;
        canUndo = true;
        emit changed();
    }
    Q_INVOKABLE void undo() { fov = 95; canUndo = false; canRedo = true; emit changed(); }
    Q_INVOKABLE void redo() { fov = 65; canUndo = true; canRedo = false; emit changed(); }
    Q_INVOKABLE void restoreDefaults() {
        ++resets;
        fov = 78;
        brightness = 50;
        unverifiedDefaults = {"vertical_screen"};
        failedDefaults = {"tilt_absolute"};
        emit changed();
    }
    // A tab refresh would call this in older builds. Navigation must stay local.
    Q_INVOKABLE void refreshControls() { ++reads; }
    Q_INVOKABLE void retryPreview() {}
    Q_INVOKABLE void attachPreview(QVideoSink *) {}

    QString status;
    QStringList unverifiedDefaults;
    QStringList failedDefaults;
    bool available = true;
    bool idleFlag = false;
    bool busy = false;
    bool editing = false;
    bool preview = true;
    bool captureActive = true;
    int autoBalance = 1;
    QStringList pendingControls;
    bool canUndo = false;
    bool canRedo = false;
    int fov = 95;
    int brightness = 50;
    int pan = 36000;
    int frequency = 0;
    int resets = 0;
    int reads = 0;

signals:
    void changed();
};

class WindowTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        WindowBackend backend;

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        auto *tabs = window->findChild<QObject *>("controlTabs");
        QVERIFY(tabs);
        QCOMPARE(tabs->property("currentIndex").toInt(), 0);
        auto *pendingBrightness = item(window->contentItem(), "controlValue-brightness");
        auto *whiteBalance = item(window->contentItem(), "controlToggle-white_balance_automatic");
        auto *balanceValue = item(window->contentItem(), "controlValue-white_balance_temperature");
        auto *previewOutput = item(window->contentItem(), "livePreview");
        QVERIFY(pendingBrightness && whiteBalance && balanceValue && previewOutput);
        QVERIFY(!item(window->contentItem(), "controlToggle-hdr"));
        QVERIFY(!balanceValue->isVisible());
        backend.pendingControls = {"brightness"};
        backend.busy = backend.editing = true;
        emit backend.changed();
        QVERIFY(!pendingBrightness->isEnabled());
        QVERIFY(whiteBalance->isEnabled());
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          whiteBalance->mapToScene(whiteBalance->boundingRect().center()).toPoint());
        QCOMPARE(backend.autoBalance, 0);
        QCOMPARE(item(window->contentItem(), "controlToggle-white_balance_automatic"), whiteBalance);
        QCOMPARE(item(window->contentItem(), "controlValue-white_balance_temperature"), balanceValue);
        QVERIFY(balanceValue->isVisible());
        QCOMPARE(balanceValue->property("displayText").toString(), QString("4500"));
        auto *temperatureUnit = item(window->contentItem(), "controlUnit-white_balance_temperature");
        QVERIFY(temperatureUnit && temperatureUnit->isVisible());
        QCOMPARE(temperatureUnit->property("text").toString(), QString("K"));
        auto *temperatureInput = balanceValue->property("contentItem").value<QQuickItem *>();
        QVERIFY(temperatureInput);
        QCOMPARE(temperatureUnit->mapToScene(QPointF(0, temperatureUnit->baselineOffset())).y(),
                 temperatureInput->mapToScene(QPointF(0, temperatureInput->baselineOffset())).y());
        auto *antiFlicker = item(window->contentItem(), "controlChoice-power_line_frequency");
        QVERIFY(antiFlicker);
        antiFlicker->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_Space);
        auto *frequencyMenu = antiFlicker->property("popup").value<QObject *>();
        QTRY_VERIFY(frequencyMenu && frequencyMenu->property("opened").toBool());
        auto *sixtyHertz = item(window->contentItem(), "controlOption-power_line_frequency-2");
        QVERIFY(sixtyHertz && sixtyHertz->isVisible());
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          sixtyHertz->mapToScene(sixtyHertz->boundingRect().center()).toPoint());
        QTRY_COMPARE(backend.frequency, 2);
        QCOMPARE(antiFlicker->property("displayText").toString(), QString("60 Hz"));
        QTRY_VERIFY(!frequencyMenu->property("visible").toBool());

        const QPointer<QQuickItem> originalFov = item(window->contentItem(), "controlChoice-fov");
        QVERIFY(originalFov && !originalFov->isVisible());
        QTest::keyClick(window, Qt::Key_3);
        QCOMPARE(tabs->property("currentIndex").toInt(), 2);
        QCOMPARE(item(window->contentItem(), "livePreview"), previewOutput);
        QVERIFY(previewOutput->isVisible());
        backend.pendingControls.clear();
        backend.busy = backend.editing = false;
        emit backend.changed();
        auto *fov = item(window->contentItem(), "controlChoice-fov");
        QVERIFY(fov && fov == originalFov && fov->isVisible());
        auto *mirror = item(window->contentItem(), "controlToggle-horizontal_flip");
        QVERIFY(mirror && mirror->isVisible());
        backend.captureActive = false;
        emit backend.changed();
        QVERIFY(!mirror->isVisible());
        backend.captureActive = true;
        emit backend.changed();
        QVERIFY(mirror->isVisible());
        auto *offset = item(window->contentItem(), "controlValue-pan_absolute");
        auto *offsetSlider = item(window->contentItem(), "controlSlider-pan_absolute");
        QVERIFY(offset && offsetSlider && offset->isVisible());
        QCOMPARE(offset->property("displayText").toString(), QString("10"));
        auto *offsetUnit = item(window->contentItem(), "controlUnit-pan_absolute");
        QVERIFY(offsetUnit && offsetUnit->isVisible());
        QCOMPARE(offsetUnit->property("text").toString(), QString("°"));
        const auto unitBounds = offsetUnit->mapRectToItem(offset, offsetUnit->boundingRect());
        const auto fieldBounds = offset->boundingRect();
        QVERIFY(unitBounds.left() > fieldBounds.center().x());
        QVERIFY(fieldBounds.contains(unitBounds));
        QCOMPARE(offsetSlider->property("from").toInt(), -10);
        QCOMPARE(offsetSlider->property("to").toInt(), 10);
        auto *offsetInput = offset->property("contentItem").value<QQuickItem *>();
        QVERIFY(offsetInput);
        QCOMPARE(offsetUnit->mapToScene(QPointF(0, offsetUnit->baselineOffset())).y(),
                 offsetInput->mapToScene(QPointF(0, offsetInput->baselineOffset())).y() - 3);
        offsetInput->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
        QTest::keyClick(window, Qt::Key_Minus);
        QTest::keyClick(window, Qt::Key_5);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(backend.pan, -18000);
        QCOMPARE(offsetSlider->property("value").toInt(), -5);
        offsetSlider->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_Right);
        QTRY_COMPARE(backend.pan, -14400);
        QCOMPARE(offset->property("displayText").toString(), QString("-4"));

        backend.pan = 1800;
        emit backend.changed();
        QTRY_COMPARE(offset->property("displayText").toString(), QString("1800"));
        QCOMPARE(offsetUnit->property("text").toString(), QString("″"));
        QCOMPARE(offsetSlider->property("value").toInt(), 1800);
        backend.pan = 0;
        emit backend.changed();
        QTRY_COMPARE(offset->property("displayText").toString(), QString("0"));
        QCOMPARE(offsetSlider->property("to").toInt(), 10);
        QVERIFY(offsetUnit->mapToItem(offset, QPointF()).x() < unitBounds.left());

        QCOMPARE(fov->property("displayText").toString(), QString("95°"));
        auto *choiceText = fov->property("contentItem").value<QQuickItem *>();
        QVERIFY(choiceText);
        QCOMPARE(choiceText->mapToScene(QPointF(choiceText->width() / 2, 0)).x(),
                 fov->mapToScene(QPointF(fov->width() / 2, 0)).x());
        QCOMPARE(choiceText->property("horizontalAlignment").toInt(), int(Qt::AlignHCenter));
        auto *choices = fov->property("popup").value<QObject *>();
        QVERIFY(choices);
        fov->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_Space);
        QTRY_VERIFY(choices->property("opened").toBool());
        auto *option = item(window->contentItem(), "controlOption-fov-2");
        QVERIFY(option);
        QCOMPARE(choices->property("width").toReal(), fov->width());
        QCOMPARE(option->height(), fov->height());
        auto *optionText = option->property("contentItem").value<QQuickItem *>();
        QVERIFY(optionText);
        QCOMPARE(optionText->property("font").value<QFont>(), choiceText->property("font").value<QFont>());
        QTest::keyClick(window, Qt::Key_Up);
        QTest::keyClick(window, Qt::Key_Up);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(!choices->property("visible").toBool());
        QTRY_VERIFY(backend.canUndo);
        QCOMPARE(backend.fov, 65);
        QCOMPARE(fov->property("displayText").toString(), QString("65°"));
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_VERIFY(backend.canRedo);
        QCOMPARE(backend.fov, 95);
        QTest::keyClick(window, Qt::Key_1);
        auto *value = item(window->contentItem(), "controlValue-brightness");
        QVERIFY(value);
        auto *input = value->property("contentItem").value<QQuickItem *>();
        QVERIFY(input);
        input->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
        QTest::keyClick(window, Qt::Key_7);
        QTest::keyClick(window, Qt::Key_2);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(backend.brightness, 72);
        auto *slider = item(window->contentItem(), "controlSlider-brightness");
        QVERIFY(slider);
        QTRY_COMPARE(slider->property("value").toInt(), 72);
        auto *track = slider->property("background").value<QQuickItem *>();
        auto *divider = item(window->contentItem(), "controlDivider-brightness");
        QVERIFY(track && divider);
        const QRectF trackScene = track->mapRectToScene(track->boundingRect());
        const QRectF dividerScene = divider->mapRectToScene(divider->boundingRect());
        QCOMPARE(trackScene.left(), dividerScene.left());
        QCOMPARE(trackScene.right(), dividerScene.right());
        const QRectF fieldScene = value->mapRectToScene(value->boundingRect());
        QCOMPARE(trackScene.right(), fieldScene.right());
        const qreal rowTop = slider->parentItem()->mapToScene(QPointF()).y();
        QCOMPARE(fieldScene.top() - rowTop, dividerScene.top() - slider->mapRectToScene(slider->boundingRect()).bottom());
        QVERIFY(fieldScene.top() > rowTop);
        slider->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_Right);
        QTRY_COMPARE(value->property("value").toInt(), 73);
        const QPoint trackClick = slider->mapToScene(QPointF(slider->width() / 4, slider->height() / 2)).toPoint();
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, trackClick);
        QVERIFY(backend.brightness >= 22 && backend.brightness <= 27);
        QCOMPARE(value->property("value").toInt(), backend.brightness);
        auto *thumb = slider->property("handle").value<QQuickItem *>();
        QVERIFY(thumb);
        QCOMPARE(track->childItems().size(), 1);
        auto *fill = track->childItems().constFirst();
        QCOMPARE(fill->mapToScene(QPointF(fill->width(), 0)).x(),
                 thumb->mapToScene(QPointF(thumb->width() / 2, 0)).x());
        qobject_cast<QQuickItem *>(tabs)->forceActiveFocus();

        auto *help = window->findChild<QObject *>("help");
        auto *shortcuts = item(window->contentItem(), "shortcutsButton");
        QVERIFY(help && shortcuts);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          shortcuts->mapToScene(shortcuts->boundingRect().center()).toPoint());
        QTRY_VERIFY(help->property("opened").toBool());
        QCOMPARE(help->property("standardButtons").toInt(), 0);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, QPoint(5, 5));
        QTest::keyClick(window, '?');
        QVERIFY(help->property("opened").toBool());
        // A Material popup animates out: `opened` drops at once, `visible` after.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        input->forceActiveFocus();
        auto *preview = item(window->contentItem(), "previewFrame");
        auto *restore = item(window->contentItem(), "restoreButton");
        auto *undo = item(window->contentItem(), "undoButton");
        auto *redo = item(window->contentItem(), "redoButton");
        QVERIFY(preview && restore && undo && redo);
        QTRY_COMPARE(restore->size(), undo->size());
        QCOMPARE(restore->size(), redo->size());
        QCOMPARE(preview->mapToScene(QPointF(0, preview->height())).y(),
                 restore->mapToScene(QPointF(0, restore->height())).y());

        QTest::keyClick(window, Qt::Key_R, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(backend.resets, 1);
        auto *status = item(window->contentItem(), "cameraStatus");
        QVERIFY(status);
        QCOMPARE(status->property("text").toString(),
                 QString("Left Portrait mode unchanged. No confirmed factory defaults. Could not restore Vertical offset."));
        QTRY_COMPARE(value->property("value").toInt(), 50);
        qobject_cast<QQuickItem *>(tabs)->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_3);
        QCoreApplication::processEvents();
        QCOMPARE(backend.reads, 0);
        QCOMPARE(item(window->contentItem(), "controlChoice-fov"), fov);
        QVERIFY(fov->isVisible());
        QCOMPARE(fov->property("displayText").toString(), QString("78°"));

        for (int pass = 0; pass < 5; ++pass) {
            QTest::keyClick(window, Qt::Key_2);
            const auto *focus = item(window->contentItem(), "controlValue-focus_absolute");
            QVERIFY(focus && !focus->isVisible());
            QTest::keyClick(window, Qt::Key_1);
            QCOMPARE(item(window->contentItem(), "controlValue-brightness"), value);
            QVERIFY(value->isVisible());
            QTest::keyClick(window, Qt::Key_3);
            QCOMPARE(item(window->contentItem(), "controlChoice-fov"), fov);
            QVERIFY(fov->isVisible());
        }
        QCoreApplication::processEvents();
        QCOMPARE(backend.reads, 0);

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(WindowTests)
#include "window_tests.moc"
