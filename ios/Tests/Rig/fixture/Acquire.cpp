// SPDX-License-Identifier: GPL-3.0-or-later
// rig-acquire: stands in for the computer's KDE Connect plugin in the tracked rig row. It asks KRdp's panel service
// for the panel the receiver requested (org.kde.krdp.PanelSessions1.acquireApproved, transport "kdeconnect", the
// panel's own identity as the authenticated one), writes the reply as JSON for the receiver, and stays on the bus:
// KRdp ends a panel's lease when its caller leaves the bus.
// Usage: rig-acquire PANEL.json REPLY.json
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QVariantMap>
#include <cstdio>
int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);
    if(argc!=3){std::fprintf(stderr,"usage: rig-acquire PANEL.json REPLY.json\n");return 2;}
    QFile panelFile(QString::fromLocal8Bit(argv[1]));
    if(!panelFile.open(QIODevice::ReadOnly)){std::fprintf(stderr,"cannot read %s\n",argv[1]);return 2;}
    const QByteArray descriptor=panelFile.readAll();
    const QString identity=QJsonDocument::fromJson(descriptor).object().value(QStringLiteral("identity")).toString();
    auto call=QDBusMessage::createMethodCall(QStringLiteral("org.kde.krdp.PanelSessions"),QStringLiteral("/PanelSessions"),
                                             QStringLiteral("org.kde.krdp.PanelSessions1"),QStringLiteral("acquireApproved"));
    call<<descriptor<<QStringLiteral("kdeconnect")<<identity;
    QDBusReply<QVariantMap> reply=QDBusConnection::sessionBus().call(call,QDBus::Block,30000);
    if(!reply.isValid()){std::fprintf(stderr,"acquireApproved failed: %s: %s\n",qPrintable(reply.error().name()),qPrintable(reply.error().message()));return 1;}
    QSaveFile out(QString::fromLocal8Bit(argv[2]));
    if(!out.open(QIODevice::WriteOnly) || out.write(QJsonDocument(QJsonObject::fromVariantMap(reply.value())).toJson(QJsonDocument::Compact))<0 || !out.commit()){
        std::fprintf(stderr,"cannot write %s\n",argv[2]);return 1;
    }
    std::printf("rig-acquire: lease held for panel %s on port %d\n",qPrintable(identity),reply.value().value(QStringLiteral("port")).toInt());
    std::fflush(stdout);
    return app.exec(); // Held until the row ends.
}
