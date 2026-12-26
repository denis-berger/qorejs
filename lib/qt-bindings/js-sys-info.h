#pragma once

#include <QByteArray>
#include <QObject>
#include <QSysInfo>

#include "js-args.h"

// Thin QObject wrapper around QSysInfo's pure-static methods so they can
// be exposed as a singleton (`QSysInfo.foo()` without `new`). QSysInfo
// itself isn't a QObject, so it has no staticMetaObject of its own.
class JsSysInfo : public QObject {
    Q_OBJECT

public:
    Q_INVOKABLE JsSysInfo(QObject* parent = nullptr) : QObject(parent) {}

    Q_INVOKABLE QString machineHostName() const         { return QSysInfo::machineHostName(); }
    Q_INVOKABLE QString kernelVersion() const           { return QSysInfo::kernelVersion(); }
    Q_INVOKABLE QString kernelType() const              { return QSysInfo::kernelType(); }
    Q_INVOKABLE QString productType() const             { return QSysInfo::productType(); }
    Q_INVOKABLE QString productVersion() const          { return QSysInfo::productVersion(); }
    Q_INVOKABLE QString prettyProductName() const       { return QSysInfo::prettyProductName(); }
    Q_INVOKABLE QString currentCpuArchitecture() const  { return QSysInfo::currentCpuArchitecture(); }
    Q_INVOKABLE QString buildAbi() const                { return QSysInfo::buildAbi(); }
    // QSysInfo returns QByteArray for these — preserve that contract;
    // V4 marshals QByteArray as an ArrayBuffer with .toString() yielding
    // the UTF-8 view, same as for QFile::readAll().
    Q_INVOKABLE QByteArray machineUniqueId() const      { return toScript(QSysInfo::machineUniqueId()); }
    Q_INVOKABLE QByteArray bootUniqueId() const         { return toScript(QSysInfo::bootUniqueId()); }
};
