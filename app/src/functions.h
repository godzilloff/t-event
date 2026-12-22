#ifndef FUNCTIONS_H
#define FUNCTIONS_H

#include <QString>
#include <QDateTime>

void splitString(const QString &inputString, QString &lastName, QString &firstNameMiddleName);

static QString formatDurationTenths(qint64 msecs);

qint64 tenthsOfDay(const QDateTime& dt);
QString formatTenths(qint64 tenths);

QString formatDbDateTime(const QDateTime& dt);
QDateTime parseDbDateTime(const QString& s);

#endif // FUNCTIONS_H
