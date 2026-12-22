// ResultsProxyModel.cpp - исправленная версия

#include "ResultsProxyModel.h"
#include "ResultColumns.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QDebug>
#include <algorithm>
#include <QTimer>
#include <QTime>
#include <QDateTime>
#include <QColor>

ResultsProxyModel::ResultsProxyModel(QObject* parent)
    : AbstractProxyModel(parent)
    , m_cacheValid(false)
    , m_sourceColumnCount(0)
    , m_currentSortColumn(-1)
    , m_currentSortOrder(Qt::AscendingOrder)
{
    setDynamicSortFilter(true);
    setSortRole(Qt::UserRole);

    qDebug() << "ResultsProxyModel created";
}

ResultsProxyModel::~ResultsProxyModel()
{
    qDebug() << "ResultsProxyModel destroyed";
}

void ResultsProxyModel::setSourceModel(QAbstractItemModel* sourceModel)
{
    qDebug() << "ResultsProxyModel::setSourceModel";

    if (this->sourceModel()) {
        disconnect(this->sourceModel(), nullptr, this, nullptr);
    }

    QSortFilterProxyModel::setSourceModel(sourceModel);

    if (sourceModel) {
        connect(sourceModel, &QAbstractItemModel::modelReset,
                this, &ResultsProxyModel::updateSourceColumnCount);
        connect(sourceModel, &QAbstractItemModel::columnsInserted,
                this, &ResultsProxyModel::updateSourceColumnCount);
        connect(sourceModel, &QAbstractItemModel::columnsRemoved,
                this, &ResultsProxyModel::updateSourceColumnCount);
        connect(sourceModel, &QAbstractItemModel::dataChanged,
                this, &ResultsProxyModel::onSourceDataChanged);
        connect(sourceModel, &QAbstractItemModel::rowsInserted,
                this, [this]() { m_cacheValid = false; rebuildCache(); });
        connect(sourceModel, &QAbstractItemModel::rowsRemoved,
                this, [this]() { m_cacheValid = false; rebuildCache(); });
    }
}

void ResultsProxyModel::updateSourceColumnCount()
{
    if (!sourceModel()) return;

    int newCount = sourceModel()->columnCount();
    if (newCount != m_sourceColumnCount && newCount > 0) {
        beginResetModel();
        m_sourceColumnCount = newCount;
        m_cacheValid = false;
        endResetModel();
    }
}

void ResultsProxyModel::onSourceDataChanged(const QModelIndex& topLeft,
                                            const QModelIndex& bottomRight,
                                            const QVector<int>& roles)
{
    Q_UNUSED(topLeft);
    Q_UNUSED(bottomRight);
    Q_UNUSED(roles);
    m_cacheValid = false;

    // Если данные изменились, пересчитываем кеш
    // rebuildCache();

    // Уведомляем view, что виртуальные колонки надо перерисовать
    if (this->rowCount() > 0) {
        QModelIndex tl = index(0, m_sourceColumnCount);
        QModelIndex br = index(this->rowCount() - 1, m_sourceColumnCount + ResultColumn::VIRTUAL_COLUMN_COUNT - 1);
        emit dataChanged(tl, br, {Qt::DisplayRole, Qt::UserRole});
    }
}

int ResultsProxyModel::columnCount(const QModelIndex& parent) const
{
    Q_UNUSED(parent);
    if (!sourceModel()) return 0;
    return sourceModel()->columnCount() + ResultColumn::VIRTUAL_COLUMN_COUNT;
}

int ResultsProxyModel::rowCount(const QModelIndex& parent) const
{
    if (!sourceModel()) return 0;
    return QSortFilterProxyModel::rowCount(parent);
}

QModelIndex ResultsProxyModel::index(int row, int column, const QModelIndex& parent) const
{
    if (!sourceModel() || row < 0 || row >= rowCount(parent) ||
        column < 0 || column >= columnCount(parent)) {
        return QModelIndex();
    }

    // Для обычных колонок используем базовую реализацию
    if (column < m_sourceColumnCount) {
        return QSortFilterProxyModel::index(row, column, parent);
    }

    // Для виртуальных колонок нам нужно получить ID результата
    // Сначала получаем прокси-индекс для первой колонки
    QModelIndex firstColIndex = QSortFilterProxyModel::index(row, 0, parent);
    if (!firstColIndex.isValid()) {
        return QModelIndex();
    }

    // Получаем исходный индекс для первой колонки
    QModelIndex sourceIndex = mapToSource(firstColIndex);
    if (!sourceIndex.isValid()) {
        return QModelIndex();
    }

    // Получаем ID из исходной модели
    qint64 resultId = sourceModel()->data(sourceIndex).toLongLong();

    // Создаем индекс с internalId = resultId
    return createIndex(row, column, quintptr(resultId));
}

QModelIndex ResultsProxyModel::parent(const QModelIndex& child) const
{
    Q_UNUSED(child);
    return QModelIndex(); // плоская модель
}

QVariant ResultsProxyModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation == Qt::Horizontal && role == Qt::DisplayRole) {
        if (section >= m_sourceColumnCount) {
            int virtualIndex = section - m_sourceColumnCount;
            switch (virtualIndex) {
            case 0: return tr("Место");
            case 1: return tr("Отставание");
            case 2: return tr("% от лидера");
            default: return QVariant();
            }
        }
    }

    return QSortFilterProxyModel::headerData(section, orientation, role);
}

QVariant ResultsProxyModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || !sourceModel()) {
        return QVariant();
    }

    const int srcCols = sourceModel()->columnCount();

    // Для обычных колонок используем базовую реализацию
    if (srcCols > 0 && index.column() < srcCols) {
        // Обработка временных колонок
        if (role == Qt::DisplayRole) {
            int col = index.column();
            // ResultTime (4), StartTime (8), FinishTime (9)
            if (col == 4 || col == 8 || col == 9) {
                QVariant originalData = QSortFilterProxyModel::data(index, role);
                QString timeStr = extractTimeFromDateTime(originalData.toString());
                if (!timeStr.isEmpty()) {
                    return timeStr;
                }
                return originalData;
            }
        }
        return QSortFilterProxyModel::data(index, role);
    }

    // Для виртуальных колонок
    if (!m_cacheValid || srcCols <= 0) {
        return QVariant();
    }

    // Получаем ID результата из internalId
    quintptr internalId = index.internalId();
    if (internalId == 0) {
        return QVariant();
    }

    qint64 resultId = static_cast<qint64>(internalId);

    if (!m_resultsCache.contains(resultId)) {
        return QVariant();
    }

    const ResultData& data = m_resultsCache[resultId];
    int virtualCol = index.column() - m_sourceColumnCount;

    if (role == Qt::UserRole) {
        switch (virtualCol) {
        case 0: return data.rank;
        case 1: return data.timeLoss;
        case 2:
            if (data.resultSeconds > 0) {
                int leaderTime = data.resultSeconds - data.timeLoss;
                if (leaderTime > 0) {
                    return (double)data.resultSeconds / leaderTime;
                }
            }
            return 1.0;
        }
    }
    else if (role == Qt::DisplayRole) {
        switch (virtualCol) {
        case 0:
            return data.rank > 0 ? QString::number(data.rank) : "—";
        case 1:
            if (data.timeLoss == 0) return "Лидер";
            if (data.timeLoss > 0) return formatTimeLoss(data.timeLoss);
            return "—";
        case 2:
            if (data.timeLoss == 0) return "100%";
            if (data.resultSeconds > 0) {
                int leaderTime = data.resultSeconds - data.timeLoss;
                if (leaderTime > 0) {
                    double percent = (double)data.resultSeconds / leaderTime * 100.0;
                    return QString("%1%").arg(percent, 0, 'f', 1);
                }
            }
            return "—";
        }
    }
    else if (role == Qt::TextAlignmentRole) {
        switch (virtualCol) {
        case 0: return Qt::AlignCenter;
        case 1:
        case 2: return QVariant(Qt::AlignRight | Qt::AlignVCenter);
        }
    }

    return QVariant();
}

qint64 ResultsProxyModel::recordId(const QModelIndex& index) const
{
    if (!index.isValid()) return -1;

    if (index.column() < m_sourceColumnCount) {
        QModelIndex sourceIndex = mapToSource(index);
        if (!sourceIndex.isValid()) return -1;

        QModelIndex idIndex = sourceModel()->index(sourceIndex.row(), 0);
        return sourceModel()->data(idIndex).toLongLong();
    }

    // Для виртуальных колонок используем internalId
    quintptr internalId = index.internalId();
    return static_cast<qint64>(internalId);
}

QModelIndex ResultsProxyModel::mapToSource(const QModelIndex& proxyIndex) const
{
    if (!proxyIndex.isValid() || !sourceModel()) {
        return QModelIndex();
    }

    // Для виртуальных колонок
    if (proxyIndex.column() >= m_sourceColumnCount) {
        quintptr internalId = proxyIndex.internalId();
        if (internalId == 0) return QModelIndex();

        // Ищем строку с таким ID в исходной модели
        for (int row = 0; row < sourceModel()->rowCount(); ++row) {
            QModelIndex idx = sourceModel()->index(row, 0);
            if (sourceModel()->data(idx).toLongLong() == static_cast<qint64>(internalId)) {
                return idx;
            }
        }
        return QModelIndex();
    }

    // Для обычных колонок используем базовую реализацию
    return QSortFilterProxyModel::mapToSource(proxyIndex);
}

QModelIndex ResultsProxyModel::mapFromSource(const QModelIndex& sourceIndex) const
{
    if (!sourceIndex.isValid() || !sourceModel()) {
        return QModelIndex();
    }

    // Получаем прокси-индекс через базовый класс
    QModelIndex proxyIndex = QSortFilterProxyModel::mapFromSource(sourceIndex);
    if (!proxyIndex.isValid()) {
        return QModelIndex();
    }

    return proxyIndex;
}

void ResultsProxyModel::sort(int column, Qt::SortOrder order)
{
    // qDebug() << "\n=== SORT CALLED ===";
    // qDebug() << "  column:" << column;
    // qDebug() << "  order:" << (order == Qt::AscendingOrder ? "ASC" : "DESC");
    // qDebug() << "  sourceColumnCount:" << m_sourceColumnCount;
    // qDebug() << "  isVirtual:" << (column >= m_sourceColumnCount);

    m_currentSortColumn = column;
    m_currentSortOrder = order;

    if (column >= m_sourceColumnCount) {
        // qDebug() << "  -> delegating to base sort(0) for virtual column";
        // QSortFilterProxyModel::sort(0, order);
        AbstractProxyModel::sort(0, order);
    } else {
        // qDebug() << "  -> delegating to base sort(" << column << ") for regular column";
        // QSortFilterProxyModel::sort(column, order);
        AbstractProxyModel::sort(column, order);
    }
    // qDebug() << "=== SORT FINISHED ===\n";
    //this->invalidate();

}

bool ResultsProxyModel::lessThan(const QModelIndex& source_left, const QModelIndex& source_right) const
{
    if (!source_left.isValid() || !source_right.isValid()) {
        return QSortFilterProxyModel::lessThan(source_left, source_right);
    }

    // Если сортировка по обычной колонке
    if (m_currentSortColumn < m_sourceColumnCount) {
        QModelIndex leftIdx = sourceModel()->index(source_left.row(), m_currentSortColumn);
        QModelIndex rightIdx = sourceModel()->index(source_right.row(), m_currentSortColumn);

        if (!leftIdx.isValid() || !rightIdx.isValid()) {
            qWarning() << "Invalid indices for comparison:" << leftIdx << rightIdx;
            return false;
        }

        QVariant leftData = sourceModel()->data(leftIdx, Qt::DisplayRole);
        QVariant rightData = sourceModel()->data(rightIdx, Qt::DisplayRole);

        // QString leftHeader = sourceModel()->headerData(m_currentSortColumn, Qt::Horizontal).toString();

        // qDebug() << "\n--- lessThan debug ---";
        // qDebug() << "  Сортировка по колонке:" << m_currentSortColumn << "(" << leftHeader << ")";
        // qDebug() << "  Левая строка:" << source_left.row()
                 // << "данные:" << leftData.toString();
        // qDebug() << "  Правая строка:" << source_right.row()
                 // << "данные:" << rightData.toString();
        // qDebug() << "  Порядок сортировки:" << (m_currentSortOrder == Qt::AscendingOrder ? "ASC" : "DESC");

        // Проверяем, являются ли данные числами в строковом формате
        bool leftOk, rightOk;
        qlonglong leftNum = leftData.toString().toLongLong(&leftOk);
        qlonglong rightNum = rightData.toString().toLongLong(&rightOk);

        bool result;
        if (leftOk && rightOk) {
            // Для чисел используем прямое сравнение
            // qDebug() << "  Числовое сравнение:" << leftNum << "vs" << rightNum;

            // ВАЖНО: lessThan ВСЕГДА отвечает на вопрос "должен ли левый элемент быть перед правым?"
            // Алгоритм сортировки сам учтет порядок ASC/DESC
            result = (leftNum < rightNum);
        } else {
            // Для строк используем QVariant::compare
            auto comparison = QVariant::compare(leftData, rightData);
            result = (comparison == QPartialOrdering::Less);

            qDebug() << "  Результат QVariant::compare:"
                     << (comparison == QPartialOrdering::Less ? "Less" :
                             (comparison == QPartialOrdering::Greater ? "Greater" :
                                  (comparison == QPartialOrdering::Equivalent ? "Equal" : "Unordered")));
        }

        // qDebug() << "  lessThan результат:" << result;
        // qDebug() << "----------------------\n";

        return result;
    }

    // Сортировка по виртуальной колонке
    // if (!m_cacheValid) {
    //     const_cast<ResultsProxyModel*>(this)->rebuildCache();
    // }
    if (!m_cacheValid) {
        return false;               // тихо, без warning
    }

    qint64 leftId = sourceModel()->data(source_left).toLongLong();
    qint64 rightId = sourceModel()->data(source_right).toLongLong();

    if (!m_resultsCache.contains(leftId) || !m_resultsCache.contains(rightId)) {
        // qWarning() << "ResultsProxyModel::lessThan - ID not found in cache:" << leftId << rightId;
        return false;
    }

    const ResultData& leftData = m_resultsCache[leftId];
    const ResultData& rightData = m_resultsCache[rightId];

    int virtualCol = m_currentSortColumn - m_sourceColumnCount;

    bool result = false;
    switch (virtualCol) {
    case 0: // Rank
        // ВАЖНО: используем ТУ ЖЕ ЛОГИКУ - отвечаем только на вопрос "меньше ли?"
        result = (leftData.rank < rightData.rank);
        // qDebug() << "  Виртуальная колонка Rank:" << leftData.rank << "<" << rightData.rank << "=" << result;
        break;
    case 1: // TimeLoss
        result = (leftData.timeLoss < rightData.timeLoss);
        // qDebug() << "  Виртуальная колонка TimeLoss:" << leftData.timeLoss << "<" << rightData.timeLoss << "=" << result;
        break;
    case 2: // Percent
        if (leftData.resultSeconds > 0 && rightData.resultSeconds > 0) {
            int leftLeader = leftData.resultSeconds - leftData.timeLoss;
            int rightLeader = rightData.resultSeconds - rightData.timeLoss;

            double leftPct = leftLeader > 0 ? (double)leftData.resultSeconds / leftLeader : 1.0;
            double rightPct = rightLeader > 0 ? (double)rightData.resultSeconds / rightLeader : 1.0;

            result = (leftPct < rightPct);
            // qDebug() << "  Виртуальная колонка Percent:" << leftPct << "<" << rightPct << "=" << result;
        } else {
            result = false;
        }
        break;
    default:
        result = false;
    }

    // qDebug() << "  lessThan результат для виртуальной колонки:" << result;
    // qDebug() << "----------------------\n";

    // ВОЗВРАЩАЕМ ТОЛЬКО result, без инверсии!
    // Алгоритм сортировки сам учтет m_currentSortOrder
    return result;
}

bool ResultsProxyModel::filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const
{
    // Базовая проверка (текстовый фильтр по regexp, если используется)
    if (!QSortFilterProxyModel::filterAcceptsRow(sourceRow, sourceParent))
        return false;

    if (!m_filterGroup.isEmpty()
        && ageGroupForSourceRow(sourceRow) != m_filterGroup)
        return false;

    if (!m_filterDistance.isEmpty()
        && distanceForSourceRow(sourceRow) != m_filterDistance)
        return false;

    if (!m_filterTeam.isEmpty()
        && delegationForSourceRow(sourceRow) != m_filterTeam)
        return false;

    return true;
}

void ResultsProxyModel::recalculateRanks()
{
    rebuildCache();
}

void ResultsProxyModel::rebuildCache()
{
    if (!sourceModel() || m_sourceColumnCount <= 0) {
        return;
    }

    emit calculationStarted();
    qDebug() << "=== ResultsProxyModel::rebuildCache() ===";

    QMap<GroupKey, QList<ResultData>> groups;
    QHash<qint64, ResultData> newCache;

    int rowCnt = sourceModel()->rowCount();
    qDebug() << "Processing" << rowCnt << "rows";

    for (int row = 0; row < rowCnt; ++row) {
        ResultData resultData;
        resultData.resultId = getResultIdForRow(row);
        resultData.participantId = getParticipantIdForRow(row);
        resultData.resultSeconds = getResultSecondsForRow(row);
        resultData.ageGroup = getAgeGroupForRow(row);
        resultData.gender = getGenderForRow(row);
        resultData.rank = 0;
        resultData.timeLoss = 0;

        newCache[resultData.resultId] = resultData;

        if (resultData.resultSeconds > 0 && !resultData.ageGroup.isEmpty()) {
            GroupKey key;
            key.ageGroup = resultData.ageGroup;
            key.gender = resultData.gender;
            groups[key].append(resultData);
        }
    }

    qDebug() << "Cached" << newCache.size() << "results in" << groups.size() << "groups";

    // Рассчитываем ранги по группам
    for (auto it = groups.begin(); it != groups.end(); ++it) {
        QList<ResultData>& groupList = it.value();

        std::sort(groupList.begin(), groupList.end(),
                  [](const ResultData& a, const ResultData& b) {
                      return a.resultSeconds < b.resultSeconds;
                  });

        if (groupList.isEmpty()) continue;

        int leaderTime = groupList.first().resultSeconds;
        int currentRank = 1;
        int prevTime = -1;

        for (int i = 0; i < groupList.size(); ++i) {
            ResultData& entry = groupList[i];

            if (entry.resultSeconds != prevTime) {
                currentRank = i + 1;
                prevTime = entry.resultSeconds;
            }

            entry.rank = currentRank;
            entry.timeLoss = entry.resultSeconds - leaderTime;

            // Обновляем в основном кеше
            if (newCache.contains(entry.resultId)) {
                newCache[entry.resultId].rank = entry.rank;
                newCache[entry.resultId].timeLoss = entry.timeLoss;
            }
        }

        qDebug() << "Group" << it.key().ageGroup << it.key().gender
                 << "processed, leader time:" << leaderTime;
    }

    // Заменяем кеш
    m_resultsCache = newCache;
    m_cacheValid = true;
    qDebug() << "=== rebuildCache() finished, cached" << m_resultsCache.size() << "results ===";

    // Уведомляем об изменении данных во всех виртуальных колонках
    if (this->rowCount() > 0) {
        QModelIndex topLeft = index(0, m_sourceColumnCount);
        QModelIndex bottomRight = index(this->rowCount() - 1,
                                        m_sourceColumnCount + ResultColumn::VIRTUAL_COLUMN_COUNT - 1);
        if (topLeft.isValid() && bottomRight.isValid()) {
            emit dataChanged(topLeft, bottomRight, {Qt::DisplayRole, Qt::UserRole});
        }
    }

    emit calculationFinished();
}

// Вспомогательные методы
qint64 ResultsProxyModel::getResultIdForRow(int sourceRow) const
{
    if (!sourceModel() || sourceRow < 0 || sourceRow >= sourceModel()->rowCount()) {
        return -1;
    }

    QModelIndex idx = sourceModel()->index(sourceRow, 0);
    return sourceModel()->data(idx).toLongLong();
}

qint64 ResultsProxyModel::getParticipantIdForRow(int sourceRow) const
{
    if (!sourceModel() || sourceRow < 0 || sourceRow >= sourceModel()->rowCount()) {
        return -1;
    }

    QModelIndex idx = sourceModel()->index(sourceRow, 11); // participant_id колонка
    return sourceModel()->data(idx).toLongLong();
}

int ResultsProxyModel::getResultSecondsForRow(int sourceRow) const
{
    if (!sourceModel() || sourceRow < 0 || sourceRow >= sourceModel()->rowCount()) {
        return 0;
    }

    QModelIndex idx = sourceModel()->index(sourceRow, 4); // result_time колонка
    bool ok;
    int seconds = sourceModel()->data(idx).toInt(&ok);

    if (!ok) {
        QString timeStr = sourceModel()->data(idx).toString();
        if (!timeStr.isEmpty()) {
            QTime time = QTime::fromString(timeStr, "hh:mm:ss.zzz");
            if (time.isValid()) {
                seconds = QTime(0,0,0).msecsTo(time) / 1000;
            }
        }
    }

    return seconds;
}

QString ResultsProxyModel::getAgeGroupForRow(int sourceRow) const
{
    if (!sourceModel() || sourceRow < 0 || sourceRow >= sourceModel()->rowCount()) {
        return QString();
    }

    QModelIndex idx = sourceModel()->index(sourceRow, 2); // age_group_name колонка
    return sourceModel()->data(idx).toString().trimmed();
}

QString ResultsProxyModel::getGenderForRow(int sourceRow) const
{
    if (!sourceModel() || sourceRow < 0 || sourceRow >= sourceModel()->rowCount()) {
        return QString();
    }

    QModelIndex idx = sourceModel()->index(sourceRow, 10); // gender колонка
    return sourceModel()->data(idx).toString().trimmed();
}

QString ResultsProxyModel::formatTimeLoss(int seconds) const
{
    if (seconds < 0) return "—";

    if (seconds < 3600) {
        int minutes = seconds / 60;
        int secs = seconds % 60;
        return QString("%1:%2").arg(minutes, 2, 10, QChar('0'))
            .arg(secs, 2, 10, QChar('0'));
    } else {
        int hours = seconds / 3600;
        int minutes = (seconds % 3600) / 60;
        int secs = seconds % 60;
        return QString("%1:%2:%3").arg(hours, 2, 10, QChar('0'))
            .arg(minutes, 2, 10, QChar('0'))
            .arg(secs, 2, 10, QChar('0'));
    }
}

void ResultsProxyModel::setVisibleColumns(const QList<int>& columns)
{
    qDebug() << "ResultsProxyModel::setVisibleColumns для" << objectName()
             << "устанавливаю:" << columns;

    beginResetModel();

    m_visibleColumns.clear();

    for (int col : columns) {
        m_visibleColumns.insert(col);
    }

    // Всегда показываем виртуальные колонки
    if (m_sourceColumnCount > 0) {
        m_visibleColumns.insert(m_sourceColumnCount + 0);
        m_visibleColumns.insert(m_sourceColumnCount + 1);
        m_visibleColumns.insert(m_sourceColumnCount + 2);
    }

    m_cacheValid = false;

    qDebug() << "  m_visibleColumns теперь:" << m_visibleColumns;

    endResetModel();
}

bool ResultsProxyModel::filterAcceptsColumn(int sourceColumn, const QModelIndex& sourceParent) const
{
    Q_UNUSED(sourceParent);

    if (m_visibleColumns.isEmpty()) {
        return true;
    }

    return m_visibleColumns.contains(sourceColumn);
}

bool ResultsProxyModel::isColumnVisible(int column) const
{
    if (m_visibleColumns.isEmpty()) {
        return true;
    }
    return m_visibleColumns.contains(column);
}

void ResultsProxyModel::setColumnVisible(int column, bool visible)
{
    if (visible) {
        m_visibleColumns.insert(column);
    } else {
        m_visibleColumns.remove(column);
    }
    invalidateFilter();
}

void ResultsProxyModel::resetModelStructure()
{
    beginResetModel();
    m_cacheValid = false;
    endResetModel();
}

QList<int> ResultsProxyModel::visibleColumns() const
{
    return m_visibleColumns.values();
}

int ResultsProxyModel::convertTimeToSeconds(const QString& timeStr) const
{
    if (timeStr.isEmpty()) return 0;

    QTime time = QTime::fromString(timeStr, "hh:mm:ss.zzz");
    if (time.isValid()) {
        return QTime(0,0,0).msecsTo(time) / 1000;
    }

    return 0;
}

void ResultsProxyModel::setTimePrecision(TimePrecision precision)
{
    if (m_timePrecision != precision) {
        m_timePrecision = precision;

        // Обновляем отображение колонок с временем
        if (sourceModel() && rowCount() > 0) {
            // Обновляем колонки: ResultTime (4), StartTime (8), FinishTime (9)
            QList<int> timeColumns = {4, 8, 9};
            for (int col : timeColumns) {
                if (col < m_sourceColumnCount) {
                    QModelIndex topLeft = index(0, col);
                    QModelIndex bottomRight = index(rowCount() - 1, col);
                    emit dataChanged(topLeft, bottomRight, {Qt::DisplayRole});
                }
            }
        }
    }
}

QString ResultsProxyModel::extractTimeFromDateTime(const QString& dateTimeStr) const
{
    if (dateTimeStr.isEmpty()) {
        return QString();
    }

    // Пробуем разные форматы
    QDateTime dt;

    // Формат с миллисекундами: "dd.MM.yyyy HH:mm:ss.zzz"
    dt = QDateTime::fromString(dateTimeStr, "dd.MM.yyyy HH:mm:ss.zzz");
    if (dt.isValid()) {
        return formatTimeWithPrecision(dt.time());
    }

    // Формат с миллисекундами: "yyyy.MM.dd HH:mm:ss.zzz"
    dt = QDateTime::fromString(dateTimeStr, "yyyy.MM.dd HH:mm:ss.zzz");
    if (dt.isValid()) {
        return formatTimeWithPrecision(dt.time());
    }

    // Формат с миллисекундами: "yyyy-MM-dd HH:mm:ss.zzz"
    dt = QDateTime::fromString(dateTimeStr, "yyyy-MM-dd HH:mm:ss.zzz");
    if (dt.isValid()) {
        return formatTimeWithPrecision(dt.time());
    }

    // Формат с секундами: "yyyy-MM-dd HH:mm:ss"
    dt = QDateTime::fromString(dateTimeStr, "yyyy-MM-dd HH:mm:ss");
    if (dt.isValid()) {
        return formatTimeWithPrecision(dt.time());
    }

    // Формат с точкой вместо двоеточия в миллисекундах
    dt = QDateTime::fromString(dateTimeStr, "yyyy-MM-dd HH:mm:ss.zzz");
    if (dt.isValid()) {
        return formatTimeWithPrecision(dt.time());
    }

    // Если не распарсилось, пробуем как время
    QTime t = QTime::fromString(dateTimeStr, "hh:mm:ss.zzz");
    if (t.isValid()) {
        return formatTimeWithPrecision(t);
    }

    t = QTime::fromString(dateTimeStr, "hh:mm:ss");
    if (t.isValid()) {
        return formatTimeWithPrecision(t);
    }

    // Возвращаем как есть
    return dateTimeStr;
}

QString ResultsProxyModel::formatTimeWithPrecision(const QTime& time) const
{
    if (!time.isValid()) {
        return QString();
    }

    // QString format;
    switch (m_timePrecision) {
    case TimePrecision::Seconds:
        // format = "hh:mm:ss";
        break;
    case TimePrecision::Tenths:
        // Десятые доли секунды
        {
        int msecc = time.msec();
            msecc /=100;
        return QString("%1:%2:%3.%4")
            .arg(time.hour(), 2, 10, QChar('0'))
            .arg(time.minute(), 2, 10, QChar('0'))
            .arg(time.second(), 2, 10, QChar('0'))
            .arg(msecc);  // Десятые
            // .arg(time.msec() / 100);  // Десятые
        }
    case TimePrecision::Hundredths:
        // Сотые доли секунды
        return QString("%1:%2:%3.%4")
            .arg(time.hour(), 2, 10, QChar('0'))
            .arg(time.minute(), 2, 10, QChar('0'))
            .arg(time.second(), 2, 10, QChar('0'))
            .arg(time.msec() / 10);   // Сотые
    case TimePrecision::Milliseconds:
        // Миллисекунды
        return QString("%1:%2:%3.%4")
            .arg(time.hour(), 2, 10, QChar('0'))
            .arg(time.minute(), 2, 10, QChar('0'))
            .arg(time.second(), 2, 10, QChar('0'))
            .arg(time.msec(), 3, 10, QChar('0'));
    }

    return time.toString("hh:mm:ss");
}

void ResultsProxyModel::setFilterGroup(const QString& group)
{
    if (m_filterGroup == group) return;
    m_filterGroup = group.trimmed();
    invalidateFilter();
}

void ResultsProxyModel::setFilterDistance(const QString& distance)
{
    if (m_filterDistance == distance) return;
    m_filterDistance = distance.trimmed();
    invalidateFilter();
}

void ResultsProxyModel::setFilterTeam(const QString& team)
{
    if (m_filterTeam == team) return;
    m_filterTeam = team.trimmed();
    invalidateFilter();
}

void ResultsProxyModel::clearFilters()
{
    const bool changed = !m_filterGroup.isEmpty()
                         || !m_filterDistance.isEmpty()
                         || !m_filterTeam.isEmpty();
    m_filterGroup.clear();
    m_filterDistance.clear();
    m_filterTeam.clear();
    if (changed) invalidateFilter();
}

QString ResultsProxyModel::ageGroupForSourceRow(int row) const
{
    if (!sourceModel()) return {};
    return sourceModel()->index(row, 2).data(Qt::DisplayRole).toString().trimmed();
}

QString ResultsProxyModel::distanceForSourceRow(int row) const
{
    if (!sourceModel()) return {};
    return sourceModel()->index(row, 12).data(Qt::DisplayRole).toString().trimmed();
}

QString ResultsProxyModel::delegationForSourceRow(int row) const
{
    if (!sourceModel()) return {};
    return sourceModel()->index(row, 3).data(Qt::DisplayRole).toString().trimmed();
}

