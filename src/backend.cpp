// SPDX-License-Identifier: GPL-3.0-only
#include "backend.h"

#include <QFileInfo>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkInterface>
#include <QSettings>
#include <QStandardPaths>
#include <pwd.h>
#include <unistd.h>

namespace {

const char SystemSocket[] = "/run/tailscale/tailscaled.sock";
const char BundledSocket[] = "/run/tailnet/tailscaled.sock";
const char RoutesKey[] = "acceptRoutes";

QString socketArg()
{
    return QStringLiteral("--socket=") + (QFileInfo::exists(SystemSocket) ? SystemSocket : BundledSocket);
}

QString unlockError(int exitCode, const QString &details)
{
    switch (exitCode) {
    case 10:
        return Backend::tr("This phone's kernel has no TUN support, so it can't run a VPN.");
    case 11:
        return Backend::tr("Tailscale could not start. %1").arg(details);
    case 12:
        return Backend::tr("Could not take control of Tailscale. %1").arg(details);
    case 13:
        return Backend::tr("Another Tailscale is already running on this phone, for example from a snap. "
                           "Stop or remove it first. Tailnet did not change it.");
    }
    if (details.contains("incorrect password") || details.contains("try again")
        || details.contains("no password was provided"))
        return Backend::tr("Wrong passcode. Try again.");
    return Backend::tr("Could not get permission to start Tailscale. %1").arg(details);
}

} // namespace

Backend::Backend(const QString &appDir, QObject *parent)
    : QObject(parent)
    , m_appDir(appDir)
    , m_acceptRoutes(QSettings().value(RoutesKey, true).toBool())
{
    if (const passwd *entry = getpwuid(getuid()))
        m_user = QString::fromLocal8Bit(entry->pw_name);

    connect(&m_poll, &QTimer::timeout, this, &Backend::refresh);
    m_poll.start(2000);

    m_loginTimeout.setSingleShot(true);
    m_loginTimeout.setInterval(30000);
    connect(&m_loginTimeout, &QTimer::timeout, this, [this] {
        m_openLogin = false;
        m_error = tr("Tailscale's login server did not answer. Check your internet connection.");
        emit changed();
    });
    refresh();
}

Backend::~Backend()
{
    // Children must not report back into a half-destroyed object.
    for (QProcess *process : findChildren<QProcess *>()) {
        process->disconnect(this);
        process->kill();
        process->waitForFinished(1000);
    }
}

Backend::State Backend::state() const
{
    if (!m_checked)
        return Checking;
    if (!m_status.valid)
        return Locked;
    if (m_status.backendState == "Running")
        return m_broken ? Broken : Connected;
    if (m_status.backendState == "Stopped")
        return Stopped;
    if (m_status.backendState == "NeedsLogin")
        return NeedsLogin;
    if (m_status.backendState == "NeedsMachineAuth")
        return NeedsApproval;
    return Starting;
}

bool Backend::working() const
{
    const bool waitingForUser = !m_openLogin && !m_status.authUrl.isEmpty();
    return m_openLogin || (m_action && !waitingForUser);
}

void Backend::refresh()
{
    if (m_statusProcess)
        return;
    auto *process = new QProcess(this);
    m_statusProcess = process;
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        process->deleteLater();
        m_statusProcess = nullptr;
        applyStatus({}, false);
    });
    connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, process](int code, QProcess::ExitStatus) {
                process->deleteLater();
                m_statusProcess = nullptr;
                const Status status = parseStatus(process->readAllStandardOutput());
                if (status.backendState != m_status.backendState)
                    m_prefsStale = true;
                applyStatus(status, code == 0);
            });
    QTimer::singleShot(8000, process, &QProcess::kill);
    process->start(m_appDir + "/bin/tailscale", {socketArg(), "status", "--json"});
}

void Backend::checkAddress()
{
    const bool missing = m_status.backendState == "Running" && m_status.usesInterface
        && !m_status.address.isEmpty()
        && !QNetworkInterface::allAddresses().contains(QHostAddress(m_status.address));
    if (!missing) {
        m_addressMissing.invalidate();
        m_broken = false;
    } else if (!m_addressMissing.isValid()) {
        m_addressMissing.start(); // it may still be on its way right after connecting
    } else if (m_addressMissing.elapsed() > 3000) {
        m_broken = true;
    }
}

void Backend::applyStatus(const Status &status, bool reachable)
{
    const QVariantList oldDevices = m_status.devices;
    m_status = reachable ? status : Status();
    checkAddress();
    if (m_status.devices != oldDevices)
        emit devicesChanged();
    if (m_status.valid && m_prefsStale)
        readPrefs();
    else
        m_checked = true;
    if (m_openLogin) {
        const bool haveUrl = m_status.backendState == "NeedsLogin" && !m_status.authUrl.isEmpty();
        if (haveUrl)
            emit loginUrlReady(m_status.authUrl);
        if (haveUrl || m_status.backendState == "Running" || m_status.backendState == "NeedsMachineAuth") {
            m_openLogin = false;
            m_loginTimeout.stop();
        }
    }
    emit changed();
}

void Backend::readPrefs()
{
    m_prefsStale = false;
    auto *process = new QProcess(this);
    connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, process] {
        process->deleteLater();
        const auto prefs = QJsonDocument::fromJson(process->readAllStandardOutput()).object();
        m_allowed = !prefs.isEmpty() && prefs.value("OperatorUser").toString() == m_user;
        m_acceptDns = prefs.value("CorpDNS").toBool(true);
        // Before login there is no choice to read yet; keep the one remembered by the app.
        if (m_status.backendState == "Running" || m_status.backendState == "Stopped")
            m_acceptRoutes = prefs.value("RouteAll").toBool(m_acceptRoutes);
        m_checked = true;
        emit changed();
    });
    QTimer::singleShot(8000, process, &QProcess::kill);
    process->start(m_appDir + "/bin/tailscale", {socketArg(), "debug", "prefs"});
}

void Backend::run(const QString &program, const QStringList &args, const QByteArray &input, Done done)
{
    if (m_action) {
        // `tailscale up` keeps waiting while the user logs in; a new action replaces it.
        m_action->disconnect(this);
        connect(m_action, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                m_action, &QObject::deleteLater);
        m_action->kill();
    }
    m_error.clear();
    auto *process = new QProcess(this);
    m_action = process;
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert("LC_ALL", "C"); // error texts are matched below
    process->setProcessEnvironment(environment);

    const auto finish = [this, process, done](int code, const QString &text) {
        process->deleteLater();
        m_action = nullptr;
        done(code, text);
        m_prefsStale = true;
        emit changed();
        refresh();
    };
    connect(process, &QProcess::errorOccurred, this, [process, finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(-1, process->errorString());
    });
    connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [process, finish](int code, QProcess::ExitStatus exit) {
                finish(exit == QProcess::NormalExit ? code : -1,
                       QString::fromUtf8(process->readAllStandardError()).trimmed());
            });
    process->start(program, args);
    process->write(input);
    process->closeWriteChannel();
    emit changed();
}

void Backend::runTailscale(const QStringList &args)
{
    run(m_appDir + "/bin/tailscale", QStringList{socketArg()} + args, {}, [this](int code, const QString &text) {
        if (code == 0)
            return;
        m_openLogin = false;
        m_loginTimeout.stop();
        // Tailscale forgets who may control it on logout; the passcode restores that.
        if (text.contains("Access denied", Qt::CaseInsensitive))
            m_allowed = false;
        else
            m_error = text;
    });
}

void Backend::unlock(const QString &passcode)
{
    const QString stateDir =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/daemon";
    QStringList helper{m_appDir + "/helper/service.sh", m_appDir + "/bin", stateDir, m_user};
    if (state() == Broken)
        helper << "restart";
    // -k makes sudo ignore cached credentials, so it always consumes the passcode from stdin.
    run("sudo",
        QStringList{"-k", "-S", "-p", "", "--", "/bin/sh"} + helper,
        passcode.toUtf8() + '\n', [this](int code, const QString &text) {
            if (code == 0)
                m_allowed = true;
            else
                m_error = unlockError(code, text);
        });
}

void Backend::connectVpn()
{
    if (state() != NeedsLogin) {
        // Without flags, `up` reconnects and leaves all settings as they are.
        runTailscale({"up"});
        return;
    }
    // Name every setting: `up` resets those left out on a new
    // login, and refuses to run if a changed one is left out on a renewed login.
    QStringList args{"up", "--json", "--operator=" + m_user,
                     QString("--accept-routes=%1").arg(m_acceptRoutes ? "true" : "false"),
                     QString("--accept-dns=%1").arg(m_acceptDns ? "true" : "false")};
    // Optional, for self-hosted Headscale servers.
    const QString server = qEnvironmentVariable("TAILNET_LOGIN_SERVER");
    if (!server.isEmpty())
        args << "--login-server=" + server;
    m_openLogin = true;
    m_loginTimeout.start();
    runTailscale(args);
}

void Backend::disconnectVpn()
{
    runTailscale({"down"});
}

void Backend::logOut()
{
    runTailscale({"logout"});
}

void Backend::setAcceptRoutes(bool accept)
{
    if (accept == m_acceptRoutes)
        return;
    m_acceptRoutes = accept;
    QSettings().setValue(RoutesKey, accept);
    emit changed();
    // Otherwise the next connectVpn() applies it.
    if (state() == Connected || state() == Stopped)
        runTailscale({"set", QString("--accept-routes=%1").arg(accept ? "true" : "false")});
}
