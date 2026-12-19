#include "VitralLocal.h"
#include <QLocalServer>
#include <QLocalSocket>
#include <QJsonDocument>
#include <QPointer>
#include <QTimer>

QObject* vitral::listen(QObject* owner, std::function<QJsonObject(QString)> handle){
    auto* server=new QLocalServer(owner);
    server->setSocketOptions(QLocalServer::UserAccessOption);
    if(!server->listen("VitralEditorV1")){delete server;return nullptr;}
    QObject::connect(server,&QLocalServer::newConnection,server,[server,handle]{
        auto* socket=server->nextPendingConnection();
        if(!socket)return;
        socket->setParent(server);
        socket->setReadBufferSize(512);
        QObject::connect(socket,&QLocalSocket::disconnected,socket,&QObject::deleteLater);
        QTimer::singleShot(60000,socket,&QLocalSocket::abort);
        auto read=[socket,handle]{
            if(socket->property("received").toBool()||!socket->canReadLine())return;
            socket->setProperty("received",true);
            QPointer<QLocalSocket> reply(socket);
            auto result=handle(QString::fromUtf8(socket->readLine().trimmed()));
            if(reply){reply->write(QJsonDocument(result).toJson(QJsonDocument::Compact)+"\n");reply->disconnectFromServer();}
        };
        QObject::connect(socket,&QLocalSocket::readyRead,socket,read);
        read();
    });
    return server;
}
