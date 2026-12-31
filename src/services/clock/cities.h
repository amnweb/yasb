#pragma once

#include <QList>
#include <QObject>
#include <QStringList>

struct City
{
    QString name;
    // The IANA name, for example Europe/Belgrade
    QString zone;
};

// All cities that can be selected
const QList<City> &cities();
// Returns an empty string if the city isn't in the list
QString zoneOf(const QString &city);

// The cities added by the user and the one shown on the bar. It is empty for local time.
class SavedCities : public QObject
{
    Q_OBJECT

public:
    static SavedCities &instance();

    const QStringList &names() const { return m_names; }
    const QString &shown() const { return m_shown; }
    void add(const QString &name);
    void remove(const QString &name);
    void show(const QString &name);

Q_SIGNALS:
    void changed();

private:
    explicit SavedCities(QObject *parent);
    void save();

    QStringList m_names;
    QString m_shown;
};
