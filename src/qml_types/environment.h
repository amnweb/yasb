#pragma once

#include <QObject>

// Gives QML access to environment variables. For example, a token can be stored in the .env file of YASB and read with
// Environment.value("GITHUB_TOKEN").
class Environment : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    // Returns an empty string if the variable doesn't exist
    Q_INVOKABLE QString value(const QString &name) const { return qEnvironmentVariable(name.toUtf8().constData()); }
};
