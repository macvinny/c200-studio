#include "device.h"

#include <QMap>
#include <QSet>
#include <linux/videodev2.h>

namespace device {
namespace {

struct AutomaticMode {
    QString key;
    int manualValue;
};

const QMap<QString, AutomaticMode> manualModes {
    {"exposure_time_absolute", {"auto_exposure", V4L2_EXPOSURE_MANUAL}},
    {"focus_absolute", {"focus_automatic_continuous", 0}},
    {"white_balance_temperature", {"white_balance_automatic", 0}},
};

QMap<QString, QVariantMap> indexControls(const QVariantList &controls) {
    QMap<QString, QVariantMap> indexed;
    for (const auto &entry : controls) {
        const auto row = entry.toMap();
        indexed.insert(row.value("key").toString(), row);
    }
    return indexed;
}

void verifyReset(Result &result, const QMap<QString, int> &targets, const QSet<QString> &confirmed) {
    const auto actual = indexControls(result.snapshot.controls);
    for (auto it = targets.cbegin(); it != targets.cend(); ++it) {
        if (actual.value(it.key()).value("value") != QVariant(it.value())) {
            result.failedDefaults.append(it.key());
            result.historyInvalid |= confirmed.contains(it.key());
        }
    }

    QMap<QString, int> recorded;
    for (const auto &change : result.changes) {
        recorded.insert(change.key, change.after);
        if (change.zoom)
            recorded.insert("zoom_absolute", change.zoom->after);
    }
    for (auto it = recorded.cbegin(); it != recorded.cend(); ++it) {
        if (actual.value(it.key()).value("value") != QVariant(it.value()))
            result.historyInvalid = true;
    }
    if (result.historyInvalid)
        result.changes.clear();
}

}

Result applyReportedDefaults(const QVariantList &controls, bool captureActive,
                             const std::function<QVariantMap(const QString &)> &query,
                             const std::function<bool(const QString &, int)> &update,
                             const std::function<Snapshot()> &readBack) {
    Result result;
    const auto initial = indexControls(controls);
    QMap<QString, int> targets;
    QSet<QString> confirmed;

    const auto restore = [&](const QString &key, bool preset = false) {
        const auto target = initial.value(key).value("defaultValue");
        if (!target.isValid()) {
            result.unverifiedDefaults.append(key);
            return;
        }
        targets.insert(key, target.toInt());
        if (requiresCapture(key) && !captureActive)
            return;
        const auto row = query(key);
        const auto previous = row.value("value");
        const auto zoomBefore = preset ? query("zoom_absolute").value("value") : QVariant{};
        if (!previous.isValid())
            return;
        if (previous == target && !zoomBefore.isValid()) {
            confirmed.insert(key);
            return;
        }
        if (!accepts(row, previous.toInt()) || !accepts(row, target.toInt()) || !update(key, target.toInt()))
            return;

        const auto actual = query(key).value("value");
        if (!actual.isValid()) {
            result.historyInvalid = true;
            return;
        }
        if (actual == target)
            confirmed.insert(key);
        Change change {key, previous.toInt(), actual.toInt()};
        if (zoomBefore.isValid()) {
            const auto zoom = query("zoom_absolute").value("value");
            if (zoom.isValid()) {
                change.zoom = ZoomChange{zoomBefore.toInt(), zoom.toInt()};
                if (actual == target) {
                    targets.insert("zoom_absolute", zoom.toInt());
                    confirmed.insert("zoom_absolute");
                }
            } else {
                result.failedDefaults.append("zoom_absolute");
                result.historyInvalid = true;
            }
        }
        if (change.changed())
            result.changes.append(change);
    };

    QStringList automaticKeys;
    for (const auto &mode : manualModes)
        automaticKeys.append(mode.key);
    for (const auto &key : automaticKeys) {
        if (initial.contains(key))
            restore(key);
    }

    const bool hasPreset = initial.value("fov").contains("defaultValue");
    for (auto it = initial.cbegin(); it != initial.cend(); ++it) {
        const auto &key = it.key();
        if (automaticKeys.contains(key) || (hasPreset && (key == "fov" || key == "zoom_absolute")))
            continue;

        // Leave automatic controls in charge of their dependent manual values.
        if (const auto mode = manualModes.constFind(key); mode != manualModes.cend()) {
            const auto active = query(mode->key).value("value");
            const auto target = initial.value(mode->key).value("defaultValue");
            if ((!active.isValid() && initial.contains(mode->key))
                || (active.isValid() && active.toInt() != mode->manualValue)
                || (target.isValid() && active != target))
                continue;
        }
        restore(key);
    }

    // The preset owns zoom. No control is written after applying it.
    if (hasPreset)
        restore("fov", true);
    result.snapshot = readBack();
    verifyReset(result, targets, confirmed);
    return result;
}

}
