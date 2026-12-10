// SPDX-License-Identifier: GPL-3.0-or-later
// rig-acquire: stands in for the computer's KDE Connect plugin in the tracked rig row. It asks KRdp's panel service
// for the panel the receiver requested (org.kde.krdp.PanelSessions1.acquireApproved, transport "kdeconnect", the
// panel's own identity as the authenticated one), writes the reply as JSON for the receiver, and stays on the bus:
// KRdp ends a panel's lease when its caller leaves the bus.
// Usage: rig-acquire PANEL.json REPLY.json
//
// rig-acquire --confirm=TRANSPORT PANEL.json CONFIRMED.json: asks the same question with that transport and writes only
// the reply's "panel", the descriptor the computer confirmed (KRdp's own discovery, "ssdp" and "usb", writes exactly that
// into the phone's connect message, which the Android app reads to know the stream's link format; row 1034, trap 71),
// then leaves the bus, which ends the lease. The reply's password and port are not written.
#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusMessage>
#include <QDBusReply>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QVariantMap>
#include <cstdio>
#include <cstring>
int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);
    QString transport=QStringLiteral("kdeconnect");
    bool confirmOnly=false;
    if(argc==4 && std::strncmp(argv[1],"--confirm=",10)==0){transport=QString::fromLocal8Bit(argv[1]+10);confirmOnly=true;++argv;--argc;}
    if(argc!=3){std::fprintf(stderr,"usage: rig-acquire [--confirm=TRANSPORT] PANEL.json REPLY.json\n");return 2;}
    QFile panelFile(QString::fromLocal8Bit(argv[1]));
    if(!panelFile.open(QIODevice::ReadOnly)){std::fprintf(stderr,"cannot read %s\n",argv[1]);return 2;}
    const QByteArray descriptor=panelFile.readAll();
    const QString identity=QJsonDocument::fromJson(descriptor).object().value(QStringLiteral("identity")).toString();
    auto call=QDBusMessage::createMethodCall(QStringLiteral("org.kde.krdp.PanelSessions"),QStringLiteral("/PanelSessions"),
                                             QStringLiteral("org.kde.krdp.PanelSessions1"),QStringLiteral("acquireApproved"));
    call<<descriptor<<transport<<identity;
    QDBusReply<QVariantMap> reply=QDBusConnection::sessionBus().call(call,QDBus::Block,30000);
    if(!reply.isValid()){std::fprintf(stderr,"acquireApproved failed: %s: %s\n",qPrintable(reply.error().name()),qPrintable(reply.error().message()));return 1;}
    // The reply's "panel" is a dictionary inside the reply's dictionary: it arrives as a D-Bus argument to demarshal.
    const QVariant panel=reply.value().value(QStringLiteral("panel"));
    const QVariantMap confirmed=panel.canConvert<QDBusArgument>() ? qdbus_cast<QVariantMap>(panel.value<QDBusArgument>()) : panel.toMap();
    if(confirmOnly && confirmed.isEmpty()){std::fprintf(stderr,"the reply carries no confirmed descriptor\n");return 1;}
    const QJsonObject written=confirmOnly ? QJsonObject::fromVariantMap(confirmed) : QJsonObject::fromVariantMap(reply.value());
    QSaveFile out(QString::fromLocal8Bit(argv[2]));
    if(!out.open(QIODevice::WriteOnly) || out.write(QJsonDocument(written).toJson(QJsonDocument::Compact))<0 || !out.commit()){
        std::fprintf(stderr,"cannot write %s\n",argv[2]);return 1;
    }
    if(confirmOnly){
        std::printf("rig-acquire: the computer confirmed panel %s over %s\n",qPrintable(identity),qPrintable(transport));
        return 0; // Leaving the bus ends the lease.
    }
    std::printf("rig-acquire: lease held for panel %s on port %d\n",qPrintable(identity),reply.value().value(QStringLiteral("port")).toInt());
    std::fflush(stdout);
    return app.exec(); // Held until the row ends.
}
