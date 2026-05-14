#pragma once

#include <QSysInfo>
#include <QObject>

class JsSysInfo : public QObject {
    Q_OBJECT
public:
    Q_INVOKABLE JsSysInfo(QObject* parent = nullptr) : QObject(parent) {}

    Q_INVOKABLE QString machineHostName()            { return QSysInfo::machineHostName(); }
    Q_INVOKABLE QString kernelVersion()              { return QSysInfo::kernelVersion(); }
    Q_INVOKABLE QString kernelType()                 { return QSysInfo::kernelType(); }
    Q_INVOKABLE QString productType()                { return QSysInfo::productType(); }
    Q_INVOKABLE QString productVersion()             { return QSysInfo::productVersion(); }
    Q_INVOKABLE QString prettyProductName()          { return QSysInfo::prettyProductName(); }
    Q_INVOKABLE QString currentCpuArchitecture()     { return QSysInfo::currentCpuArchitecture(); }
    Q_INVOKABLE QString buildAbi()                   { return QSysInfo::buildAbi(); }
    Q_INVOKABLE QString machineUniqueId()            { return QSysInfo::machineUniqueId(); }
    Q_INVOKABLE QString bootUniqueId()               { return QSysInfo::bootUniqueId(); }
};
