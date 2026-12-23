#include "status.h"
#include <QtTest>

// JSON with ' for " (moc cannot parse raw strings).
static QByteArray json(QByteArray text) { return text.replace('\'', '"'); }

static const QByteArray LoggedOut = json("{'BackendState':'NeedsLogin','AuthURL':'https://x/a/1',"
    "'TailscaleIPs':null,'Self':{'TailscaleIPs':null},'CurrentTailnet':null,'Peer':null}");
static const QByteArray Running = json("{'BackendState':'Running','Self':{'HostName':'phone',"
    "'TailscaleIPs':['100.64.0.1','fd7a::1']},'CurrentTailnet':{'Name':'me'},'Peer':{"
    "'a':{'HostName':'localhost','DNSName':'zeta.t.ts.net.','Online':true,'TailscaleIPs':['100.64.0.2'],'PrimaryRoutes':['192.168.1.0/24']},"
    "'b':{'HostName':'alpha','DNSName':'','Online':false,'TailscaleIPs':['100.64.0.3']},"
    "'c':{'HostName':'Beta','DNSName':'beta.t.ts.net.','Online':true,'TailscaleIPs':['100.64.0.4']}}}");

class TestStatus : public QObject
{
    Q_OBJECT
private slots:
    void rejectsGarbage()
    {
        QVERIFY(!parseStatus("").valid);
        QVERIFY(!parseStatus("not json").valid);
        QVERIFY(!parseStatus("{}").valid);
    }
    void readsLoggedOut()
    {
        const auto s = parseStatus(LoggedOut);
        QVERIFY(s.valid);
        QCOMPARE(s.authUrl, QString("https://x/a/1"));
        QCOMPARE(s.address, QString());
        QVERIFY(s.devices.isEmpty());
    }
    void readsAndSortsDevices()
    {
        const auto s = parseStatus(Running);
        QCOMPARE(s.address, QString("100.64.0.1"));
        QCOMPARE(s.network, QString("me"));
        QStringList names;
        for (const auto &d : s.devices)
            names << d.toMap()["name"].toString();
        QCOMPARE(names, QStringList({"beta", "zeta", "alpha"}));
        QCOMPARE(s.devices[1].toMap()["routes"].toString(), QString("192.168.1.0/24"));
    }
};
QTEST_GUILESS_MAIN(TestStatus)
#include "tst_status.moc"
