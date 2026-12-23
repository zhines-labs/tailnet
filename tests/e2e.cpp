// Drives the real backend against real sudo, systemd, tailscaled and a Headscale server.
// Run through tests/e2e.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QProcess>
#include <QThread>
#include <cstdio>
#include <cstdlib>

static void waitFor(const char *what, const std::function<bool()> &condition, Backend &b)
{
    QElapsedTimer t;
    t.start();
    while (!condition()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QThread::msleep(20);
        if (t.elapsed() > 25000) {
            printf("FAIL %s (state %d, error: %s)\n", what, b.state(), qPrintable(b.error()));
            exit(1);
        }
    }
    printf("ok   %s\n", what);
    fflush(stdout);
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    app.setApplicationName("tailnet.ubapps");
    Backend b(argv[1]);
    QString url;
    QObject::connect(&b, &Backend::loginUrlReady, [&](const QString &u) { url = u; });
    const auto is = [&](Backend::State s) { return [&b, s] { return b.state() == s && !b.working(); }; };
    const auto logIn = [&] {
        url.clear();
        b.connectVpn();
        waitFor("login page offered", [&] { return !url.isEmpty(); }, b);
        // The test's stand-in for logging in with the browser.
        QProcess::execute("/e2e/approve.sh", {url});
        waitFor("connected", is(Backend::Connected), b);
    };

    const auto ping = [&] {
        waitFor("home device reachable", [&] {
            for (const auto &d : b.devices())
                if (d.toMap()["name"] == "homepc")
                    return QProcess::execute("ping", {"-c", "2", "-W", "3", d.toMap()["address"].toString()}) == 0;
            return false;
        }, b);
    };
    const auto loseAddressAndRepair = [&] {
        QProcess::execute("sh", {"-c", "echo 1234 | sudo -S -p '' ip -4 addr flush dev tailscale0"});
        waitFor("lost address noticed", is(Backend::Broken), b);
        b.unlock("1234");
        waitFor("repaired", is(Backend::Connected), b);
        ping();
    };

    const QByteArray mode = argc > 2 ? argv[2] : "";
    if (mode == "foreign") { // another Tailscale that the app cannot control
        waitFor("locked at first", is(Backend::Locked), b);
        b.unlock("1234");
        waitFor("refused to start a second one", [&] { return b.error().contains("Another Tailscale"); }, b);
        puts("PASS");
        return 0;
    }
    if (mode == "existing") { // a Tailscale that was installed and logged in before the app
        waitFor("existing connection shown", is(Backend::Connected), b);
        waitFor("no control without passcode", [&] { return !b.allowed() && !b.acceptRoutes(); }, b);
        b.disconnectVpn();
        waitFor("disconnect refused", [&] { return !b.working() && b.state() == Backend::Connected; }, b);
        b.unlock("1234");
        waitFor("control allowed", [&] { return b.allowed() && !b.working(); }, b);
        b.disconnectVpn();
        waitFor("disconnected", is(Backend::Stopped), b);
        b.connectVpn();
        waitFor("reconnected", is(Backend::Connected), b);
        waitFor("still allowed", [&] { return b.allowed(); }, b);
        b.setAcceptRoutes(true);
        waitFor("routes switched on", [&] { return !b.working() && b.acceptRoutes(); }, b);
        loseAddressAndRepair();
        puts("PASS");
        return 0;
    }

    waitFor("locked at first", is(Backend::Locked), b);
    b.unlock("0000");
    waitFor("wrong passcode reported", [&] { return b.error().contains("Wrong passcode"); }, b);
    b.unlock("1234");
    waitFor("service started", is(Backend::NeedsLogin), b);
    logIn();
    waitFor("home device listed", [&] { return b.devices().size() == 1; }, b);
    ping();
    loseAddressAndRepair();
    b.disconnectVpn();
    waitFor("disconnected", is(Backend::Stopped), b);
    b.connectVpn();
    waitFor("reconnected without passcode", is(Backend::Connected), b);
    b.logOut();
    waitFor("logged out", [&] { return b.state() == Backend::NeedsLogin && !b.allowed(); }, b);
    b.unlock("1234");
    waitFor("control allowed again", [&] { return b.allowed() && !b.working(); }, b);
    logIn();
    puts("PASS");
    return 0;
}
