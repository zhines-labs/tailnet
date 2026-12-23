#include "backend.h"
#include <QtTest>

// JSON with ' for " (moc cannot parse raw strings).
static QByteArray json(QByteArray text) { return text.replace('\'', '"'); }

class TestBackend : public QObject
{
    Q_OBJECT
    QScopedPointer<QTemporaryDir> dir;

    void write(const QString &name, const QByteArray &data = {})
    {
        // Rename into place, so a poll never sees a half-written file.
        QFile f(dir->filePath(name + ".new"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(data);
        f.close();
        QFile::remove(dir->filePath(name));
        QVERIFY(f.rename(dir->filePath(name)));
    }
    QString calls()
    {
        QFile f(dir->filePath("calls"));
        f.open(QIODevice::ReadOnly);
        return f.readAll();
    }

private slots:
    void init()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName("tailnet-test");
        QSettings().clear();
        dir.reset(new QTemporaryDir);
        qputenv("FAKE_DIR", dir->path().toLocal8Bit());
    }
    void lockedWithoutService()
    {
        Backend b(FAKE_DIR);
        QCOMPARE(b.state(), Backend::Checking);
        QTRY_COMPARE(b.state(), Backend::Locked);
    }
    void lockedWhenClientIsMissing()
    {
        Backend b("/nonexistent");
        QTRY_COMPARE(b.state(), Backend::Locked);
    }
    void opensLoginPageOnce()
    {
        write("status.json", json("{'BackendState':'NeedsLogin','AuthURL':''}"));
        write("hang");
        Backend b(FAKE_DIR);
        QSignalSpy spy(&b, &Backend::loginUrlReady);
        QTRY_COMPARE(b.state(), Backend::NeedsLogin);
        b.connectVpn();
        QVERIFY(b.working());
        write("status.json", json("{'BackendState':'NeedsLogin','AuthURL':'https://x/a/1'}"));
        QTRY_COMPARE(spy.count(), 1);
        QVERIFY(!b.working()); // the user can press "Log in" again
        QTest::qWait(2500);
        QCOMPARE(spy.count(), 1);
        QVERIFY(calls().contains("--operator="));
        QVERIFY(calls().contains("--accept-routes=true"));
        write("status.json", json("{'BackendState':'Running'}"));
        QTRY_COMPARE(b.state(), Backend::Connected);
    }
    void asksForPasscodeWhenAccessIsLost()
    {
        write("status.json", json("{'BackendState':'NeedsLogin','AuthURL':''}"));
        write("deny");
        Backend b(FAKE_DIR);
        QTRY_COMPARE(b.state(), Backend::NeedsLogin);
        b.connectVpn();
        write("prefs.json", json("{'OperatorUser':'somebody-else'}"));
        QTRY_VERIFY(!b.allowed());
        QVERIFY(!b.working());
        QTest::qWait(2500);
        QVERIFY(!b.allowed());
    }
    void showsExistingTailscaleBeforePermission()
    {
        write("status.json", json("{'BackendState':'Running','Self':{'TailscaleIPs':['127.0.0.1']}}"));
        write("prefs.json", json("{'RouteAll':false,'OperatorUser':'somebody-else'}"));
        Backend b(FAKE_DIR);
        QTRY_COMPARE(b.state(), Backend::Connected);
        QVERIFY(!b.allowed());
        QVERIFY(!b.acceptRoutes()); // its own setting, not the app's default
        QCOMPARE(b.address(), QString("127.0.0.1"));
    }
    void renewedLoginKeepsDnsSetting()
    {
        write("status.json", json("{'BackendState':'NeedsLogin','AuthURL':''}"));
        write("prefs.json", json("{'CorpDNS':false}"));
        Backend b(FAKE_DIR);
        QTRY_COMPARE(b.state(), Backend::NeedsLogin);
        b.connectVpn();
        QTRY_VERIFY(calls().contains("--accept-dns=false"));
    }
    void noticesMissingAddress()
    {
        const auto status = json("{'BackendState':'Running','Self':{'TailscaleIPs':['100.64.0.9']}}");
        write("status.json", status);
        Backend b(FAKE_DIR);
        QTRY_COMPARE(b.state(), Backend::Connected); // tolerated for a moment
        QTRY_COMPARE_WITH_TIMEOUT(b.state(), Backend::Broken, 8000);
        write("status.json", QByteArray(status).replace("100.64.0.9", "127.0.0.1"));
        QTRY_COMPARE(b.state(), Backend::Connected);
    }
    void userspaceModeNeedsNoAddress()
    {
        write("status.json", json("{'BackendState':'Running','TUN':false,'Self':{'TailscaleIPs':['100.64.0.9']}}"));
        Backend b(FAKE_DIR);
        QTest::qWait(6500);
        QCOMPARE(b.state(), Backend::Connected);
    }
    void reconnectsWithoutTouchingSettings()
    {
        write("status.json", json("{'BackendState':'Stopped'}"));
        Backend b(FAKE_DIR);
        QTRY_COMPARE(b.state(), Backend::Stopped);
        b.connectVpn();
        QTRY_VERIFY(calls().contains("up\n"));
        QVERIFY(!calls().contains("--accept-routes"));
    }
    void routesSettingIsAppliedAndRemembered()
    {
        write("status.json", json("{'BackendState':'Running'}"));
        Backend b(FAKE_DIR);
        QTRY_COMPARE(b.state(), Backend::Connected);
        b.setAcceptRoutes(false);
        QTRY_VERIFY(calls().contains("set --accept-routes=false"));
        QVERIFY(!Backend(FAKE_DIR).acceptRoutes());
    }
    void unchangedDevicesAreNotAnnounced()
    {
        write("status.json", json("{'BackendState':'Running','Peer':{'a':{'HostName':'pc'}}}"));
        Backend b(FAKE_DIR);
        QSignalSpy spy(&b, &Backend::devicesChanged);
        QTRY_COMPARE(b.devices().size(), 1);
        QTest::qWait(2500);
        QCOMPARE(spy.count(), 1);
    }
};
QTEST_GUILESS_MAIN(TestBackend)
#include "tst_backend.moc"
