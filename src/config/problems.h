#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// The problems found in a config, by the path of the option
class Problems
{
public:
    void add(const QStringList &path, const QString &message);
    qsizetype count() const { return m_problems.size(); }
    // Returns the options as nested YAML with a list of problems for each
    QString toYaml() const;

private:
    struct Problem
    {
        QStringList path;
        QString message;
    };
    QList<Problem> m_problems;
};
