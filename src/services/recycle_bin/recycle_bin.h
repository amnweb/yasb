#pragma once

#include <QObject>
#include <QtQmlIntegration/qqmlintegration.h>

// The content of the Recycle Bin on all drives
class RecycleBin : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(qulonglong itemCount READ itemCount NOTIFY changed)
    Q_PROPERTY(qulonglong sizeBytes READ sizeBytes NOTIFY changed)

public:
    explicit RecycleBin(QObject *parent = nullptr);

    qulonglong itemCount() const;
    qulonglong sizeBytes() const;

    Q_INVOKABLE void open();
    // Windows asks the user for confirmation
    Q_INVOKABLE void empty();

Q_SIGNALS:
    void changed();
};
