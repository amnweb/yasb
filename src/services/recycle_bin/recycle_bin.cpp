#include "services/recycle_bin/recycle_bin.h"

#include "services/recycle_bin/recycle_bin_monitor.h"
#include "win/shell/shell.h"

#include <QCoreApplication>
#include <QTimer>

RecycleBin::RecycleBin(QObject *parent)
    : QObject(parent)
{
    RecycleBinMonitor &monitor = RecycleBinMonitor::instance();
    connect(&monitor, &RecycleBinMonitor::changed, this, &RecycleBin::changed);
    monitor.join(this);
}

qulonglong RecycleBin::itemCount() const
{
    return RecycleBinMonitor::instance().contents().items;
}

qulonglong RecycleBin::sizeBytes() const
{
    return RecycleBinMonitor::instance().contents().bytes;
}

void RecycleBin::open()
{
    // Delay this, because Explorer can take the focus and close the menu of the widget
    QTimer::singleShot(0, qApp, [] { win::shellOpen(u"shell:::{645FF040-5081-101B-9F08-00AA002F954E}"_s); });
}

void RecycleBin::empty()
{
    RecycleBinMonitor::empty();
}
