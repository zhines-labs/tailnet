// SPDX-License-Identifier: GPL-3.0-only
#include "status.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <algorithm>

namespace {

QString firstAddress(const QJsonObject &node)
{
    return node.value("TailscaleIPs").toArray().at(0).toString();
}

QVariantMap toDevice(const QJsonObject &node)
{
    // The DNS name is unique in the network; HostName may be "localhost" on phones.
    QString name = node.value("DNSName").toString().section('.', 0, 0);
    if (name.isEmpty())
        name = node.value("HostName").toString();

    QStringList routes;
    for (const auto &route : node.value("PrimaryRoutes").toArray())
        routes << route.toString();

    return {{"name", name},
            {"address", firstAddress(node)},
            {"os", node.value("OS").toString()},
            {"online", node.value("Online").toBool()},
            {"routes", routes.join(", ")}};
}

} // namespace

Status parseStatus(const QByteArray &json)
{
    Status status;
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    status.backendState = root.value("BackendState").toString();
    if (status.backendState.isEmpty())
        return status;

    status.valid = true;
    status.authUrl = root.value("AuthURL").toString();
    const QJsonObject self = root.value("Self").toObject();
    status.address = firstAddress(self);
    status.usesInterface = root.value("TUN").toBool(true);
    status.hostName = self.value("HostName").toString();
    status.network = root.value("CurrentTailnet").toObject().value("Name").toString();

    for (const auto &peer : root.value("Peer").toObject())
        status.devices << toDevice(peer.toObject());
    std::sort(status.devices.begin(), status.devices.end(), [](const QVariant &a, const QVariant &b) {
        const auto left = a.toMap(), right = b.toMap();
        if (left["online"] != right["online"])
            return left["online"].toBool();
        return left["name"].toString().compare(right["name"].toString(), Qt::CaseInsensitive) < 0;
    });
    return status;
}
