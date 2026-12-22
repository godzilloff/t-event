#include "CsvImporter.h"
#include "DatabaseManager.h"
#include <QFile>
#include <QTextStream>
#include <QDebug>
#include <QRegularExpression>

CsvImporter::CsvImporter(QObject* parent) : QObject(parent) {}

bool CsvRecord::isValid() const
{
    return !fullName.isEmpty() && 
           !delegationName.isEmpty() && 
           !bibNumber.isEmpty() &&
           !ageGroup.isEmpty();
}

QString CsvRecord::toString() const
{
    return QString("%1 | %2 | %3 | №%4")
        .arg(fullName,delegationName,ageGroup,bibNumber);
}

// Формат csv с сайта orgeo.ru:
//Группа;ФИО;Коллектив;Представитель;Разряд;Номер;Год рождения;Номер чипа;Комментарий;
CsvRecord CsvImporter::parseLine(const QString& line)
{
    CsvRecord record;
    
    // Разделяем строку по точке с запятой
    QStringList parts = line.split(';');
    
    if (parts.size() >= 8) {
        record.ageGroup = sanitizeString(parts.value(0));
        record.fullName = sanitizeString(parts.value(1));
        record.delegationName = sanitizeString(parts.value(2));
        record.sportRank = sanitizeString(parts.value(3));
        record.bibNumber = sanitizeString(parts.value(4));
        record.birthYear = sanitizeString(parts.value(5));
        record.chipNumber = sanitizeString(parts.value(6));
        record.comment = sanitizeString(parts.value(7));
    }
    
    return record;
}

bool CsvImporter::validateRecord(const CsvRecord& record)
{
    // Проверяем обязательные поля
    if (record.fullName.isEmpty()) {
        m_lastError = tr("Отсутствует ФИО участника");
        return false;
    }
    
    if (record.delegationName.isEmpty()) {
        m_lastError = tr("Отсутствует название делегации");
        return false;
    }
    
    if (record.bibNumber.isEmpty()) {
        m_lastError = tr("Отсутствует номер участника");
        return false;
    }
    
    // Проверяем формат номера участника
    bool ok;
    const int bibNumber = record.bibNumber.toInt(&ok);
    if (!ok || bibNumber <= 0) {
        m_lastError = tr("Некорректный номер участника: %1").arg(record.bibNumber);
        return false;
    }
    
    // Проверяем год рождения
    if (!record.birthYear.isEmpty()) {
        int year = record.birthYear.toInt(&ok);
        if (!ok || year < 1900 || year > QDate::currentDate().year()) {
            m_lastError = tr("Некорректный год рождения: %1").arg(record.birthYear);
            return false;
        }
    }
    
    // Проверяем номер чипа
    if (!record.chipNumber.isEmpty()) {
        const int chipNumber = record.chipNumber.toInt(&ok);
        if ((!ok && record.chipNumber != "0")||(chipNumber < 0)) {
            m_lastError = tr("Некорректный номер чипа: %1").arg(record.chipNumber);
            return false;
        }
    }
    
    return true;
}

QString CsvImporter::sanitizeString(const QString& str)
{
    QString result = str.trimmed();
    
    // Убираем лишние пробелы
    result = result.simplified();
    
    // Убираем кавычки если есть
    if (result.startsWith('"') && result.endsWith('"')) {
        result = result.mid(1, result.length() - 2);
    }
    
    return result;
}

bool CsvImporter::importFromFile(const QString& filePath, QList<CsvRecord>& records)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        m_lastError = tr("Не удалось открыть файл: %1").arg(file.errorString());
        return false;
    }
    
    QTextStream in(&file);
    
    int lineNumber = 0;
    records.clear();
    m_importedCount = 0;
    m_errorCount = 0;
    
    while (!in.atEnd()) {
        QString line = in.readLine();
        lineNumber++;
        
        // Пропускаем пустые строки
        if (line.trimmed().isEmpty()) {
            continue;
        }
        
        CsvRecord record = parseLine(line);
        
        if (validateRecord(record)) {
            records.append(record);
            m_importedCount++;
        } else {
            qWarning() << tr("Ошибка в строке %1: %2").arg(lineNumber).arg(m_lastError);
            m_errorCount++;
        }
        
        emit progressChanged(lineNumber, -1);
    }
    
    file.close();
    
    return m_importedCount > 0;
}

bool CsvImporter::importFromString(const QString& csvData, QList<CsvRecord>& records)
{
    QStringList lines = csvData.split('\n', Qt::SkipEmptyParts);
    
    records.clear();
    m_importedCount = 0;
    m_errorCount = 0;
    
    for (int i = 0; i < lines.size(); ++i) {
        QString line = lines[i].trimmed();
        if (line.isEmpty()) {
            continue;
        }
        
        CsvRecord record = parseLine(line);
        
        if (validateRecord(record)) {
            records.append(record);
            m_importedCount++;
        } else {
            qWarning() << tr("Ошибка в строке %1: %2").arg(i + 1).arg(m_lastError);
            m_errorCount++;
        }
        
        emit progressChanged(i + 1, lines.size());
    }
    
    return m_importedCount > 0;
}
