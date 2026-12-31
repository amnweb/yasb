#pragma once

#include <QObject>
#include <QUrl>

// The current Windows user
class User : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QString email READ email CONSTANT)
    // Administrator or Standard User
    Q_PROPERTY(QString accountType READ accountType CONSTANT)
    Q_PROPERTY(QUrl picture READ picture CONSTANT)

public:
    using QObject::QObject;

    QString name() const;
    QString email() const;
    QString accountType() const;
    QUrl picture() const;
};
