#pragma once
#include <QJsonObject>
#include <functional>
namespace vitral {
QObject* listen(QObject* owner, std::function<QJsonObject(QString)> handle);
}
