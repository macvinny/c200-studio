#pragma once

#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <functional>
#include <optional>
#include <utility>

namespace device {

struct Snapshot {
    QString path;
    QVariantList controls;
    int error = 0;
    bool captureBusy = false;
};

struct ZoomChange {
    int before;
    int after;
};

struct Change {
    QString key;
    int before = 0;
    int after = 0;
    std::optional<ZoomChange> zoom = std::nullopt;

    bool changed() const { return before != after || (zoom && zoom->before != zoom->after); }
    void reverse() {
        std::swap(before, after);
        if (zoom)
            std::swap(zoom->before, zoom->after);
    }
};

struct Result {
    Snapshot snapshot;
    Change change;
    int error = 0;
    bool confirmed = false;
    QList<Change> changes;
    QStringList unverifiedDefaults;
    QStringList failedDefaults;
    bool historyInvalid = false;
};

inline bool requiresCapture(const QString &key) { return key == "horizontal_flip"; }

bool accepts(const QVariantMap &row, int value);
Snapshot read();
Result write(const Snapshot &expected, const QString &key, int value);
Result replay(const Snapshot &expected, const QList<Change> &steps, bool reverse, bool captureActive);
Result restoreDefaults(const Snapshot &expected, bool captureActive);
Result applyReportedDefaults(const QVariantList &controls, bool captureActive,
                             const std::function<QVariantMap(const QString &)> &query,
                             const std::function<bool(const QString &, int)> &set,
                             const std::function<Snapshot()> &readBack);

}
