// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "status.h"

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QTimer>
#include <functional>

// Drives the bundled `tailscale` command line client. Every call is asynchronous.
class Backend : public QObject
{
    Q_OBJECT
    Q_PROPERTY(State state READ state NOTIFY changed)
    Q_PROPERTY(bool allowed READ allowed NOTIFY changed)
    Q_PROPERTY(bool working READ working NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString address READ address NOTIFY changed)
    Q_PROPERTY(QString hostName READ hostName NOTIFY changed)
    Q_PROPERTY(QString network READ network NOTIFY changed)
    Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)
    Q_PROPERTY(bool acceptRoutes READ acceptRoutes WRITE setAcceptRoutes NOTIFY changed)

public:
    // Broken: Tailscale reports a connection, but its address is missing from the phone's
    // network interface, so no app can use it. Only a service restart brings it back.
    enum State { Checking, Locked, NeedsLogin, NeedsApproval, Stopped, Starting, Connected, Broken };
    Q_ENUM(State)

    // appDir holds bin/ and helper/. A Tailscale that is already installed on the phone is
    // used if there is one; otherwise the helper starts the bundled one.
    explicit Backend(const QString &appDir, QObject *parent = nullptr);
    ~Backend() override;

    State state() const;
    // Whether this user may control Tailscale without the passcode.
    bool allowed() const { return m_allowed; }
    // False while `up` merely waits for the user to finish logging in elsewhere.
    bool working() const;
    QString error() const { return m_error; }
    QString address() const { return m_status.address; }
    QString hostName() const { return m_status.hostName; }
    QString network() const { return m_status.network; }
    QVariantList devices() const { return m_status.devices; }
    bool acceptRoutes() const { return m_acceptRoutes; }
    void setAcceptRoutes(bool accept);

    Q_INVOKABLE void refresh();
    // Starts Tailscale if needed (restarts it when Broken) and gains control over it.
    Q_INVOKABLE void unlock(const QString &passcode);
    Q_INVOKABLE void connectVpn();
    Q_INVOKABLE void disconnectVpn();
    Q_INVOKABLE void logOut();

signals:
    void changed();
    void devicesChanged(); // separate, so polling doesn't rebuild an unchanged list
    void loginUrlReady(const QString &url);

private:
    using Done = std::function<void(int exitCode, const QString &errorText)>;
    void run(const QString &program, const QStringList &args, const QByteArray &input, Done done);
    void readPrefs();
    void runTailscale(const QStringList &args);
    void checkAddress();
    void applyStatus(const Status &status, bool reachable);

    QString m_appDir;
    QString m_user;
    Status m_status;
    QString m_error;
    QTimer m_poll;
    QTimer m_loginTimeout;
    QPointer<QProcess> m_statusProcess;
    QPointer<QProcess> m_action;
    QElapsedTimer m_addressMissing;
    bool m_broken = false;
    bool m_checked = false;
    bool m_prefsStale = true;
    bool m_allowed = false;
    bool m_openLogin = false;
    bool m_acceptRoutes = true;
    bool m_acceptDns = true;
};
