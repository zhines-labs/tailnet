// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QByteArray>
#include <QString>
#include <QVariantList>

// The parts of `tailscale status --json` that the app shows.
struct Status {
    bool valid = false;
    QString backendState;
    QString authUrl;
    QString address;
    bool usesInterface = true; // false in Tailscale's userspace mode
    QString hostName;
    QString network;
    QVariantList devices; // maps: name, address, os, online, routes
};

Status parseStatus(const QByteArray &json);
