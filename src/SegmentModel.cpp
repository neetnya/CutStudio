#include "SegmentModel.h"

#include <algorithm>
#include <cmath>

static const char* kSegmentPalette[] = {
    "#3B82F6", "#10B981", "#F59E0B", "#EC4899",
    "#8B5CF6", "#06B6D4", "#F97316", "#84CC16"
};

SegmentModel::SegmentModel(QObject* parent) : QAbstractListModel(parent) {}

int SegmentModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return segments_.size();
}

QVariant SegmentModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= segments_.size())
        return {};
    const auto& seg = segments_[index.row()];
    switch (role) {
    case NameRole: return seg.name;
    case StartRole: return seg.startSeconds;
    case EndRole: return seg.endSeconds;
    case DurationRole: return seg.duration();
    case EnabledRole: return seg.enabled;
    case ColorRole: return seg.color;
    case SummaryRole:
        return QString("%1  |  %2 -> %3 (%4s)")
            .arg(seg.name, formatTime(seg.startSeconds), formatTime(seg.endSeconds),
                 QString::number(seg.duration(), 'f', 2));
    default: return {};
    }
}

QHash<int, QByteArray> SegmentModel::roleNames() const {
    return {
        {NameRole, "name"},
        {StartRole, "startSeconds"},
        {EndRole, "endSeconds"},
        {DurationRole, "durationSeconds"},
        {EnabledRole, "enabled"},
        {ColorRole, "color"},
        {SummaryRole, "summary"}
    };
}

void SegmentModel::setSelectedIndex(int idx) {
    if (segments_.isEmpty()) idx = -1;
    else idx = std::clamp(idx, 0, static_cast<int>(segments_.size()) - 1);
    if (selectedIndex_ != idx) {
        selectedIndex_ = idx;
        emit selectedIndexChanged();
        emit selectedBoundsChanged();
    }
}

double SegmentModel::selectedStart() const {
    if (selectedIndex_ < 0 || selectedIndex_ >= segments_.size()) return -1.0;
    return segments_[selectedIndex_].startSeconds;
}

double SegmentModel::selectedEnd() const {
    if (selectedIndex_ < 0 || selectedIndex_ >= segments_.size()) return -1.0;
    return segments_[selectedIndex_].endSeconds;
}

QVector<ClipSegment> SegmentModel::enabledSegments() const {
    QVector<ClipSegment> out;
    for (const auto& s : segments_) {
        if (s.enabled && s.endSeconds > s.startSeconds + 0.01) out.push_back(s);
    }
    return out;
}

void SegmentModel::clear() {
    beginResetModel();
    segments_.clear();
    selectedIndex_ = -1;
    colorCounter_ = 0;
    nextSegmentId_ = 1;
    endResetModel();
    emit countChanged();
    emit selectedIndexChanged();
    emit selectedBoundsChanged();
    emit segmentsModified();
}

int SegmentModel::addSegment(const QString& name, double startSec, double endSec) {
    const int row = segments_.size();
    beginInsertRows(QModelIndex(), row, row);
    ClipSegment seg;
    int id = nextSegmentId_++;
    seg.name = name.isEmpty() ? QString("分段 %1").arg(id) : name;
    seg.startSeconds = std::max(0.0, startSec);
    seg.endSeconds = std::max(seg.startSeconds + 0.1, endSec);
    seg.enabled = true;
    seg.color = kSegmentPalette[colorCounter_++ % 8];
    segments_.push_back(seg);
    endInsertRows();
    emit countChanged();
    setSelectedIndex(row);
    emit selectedBoundsChanged();
    emit segmentsModified();
    return row;
}

void SegmentModel::removeSegment(int index) {
    if (index < 0 || index >= segments_.size()) return;
    beginRemoveRows(QModelIndex(), index, index);
    segments_.removeAt(index);
    endRemoveRows();
    emit countChanged();
    if (segments_.isEmpty()) setSelectedIndex(-1);
    else setSelectedIndex(std::min(index, static_cast<int>(segments_.size()) - 1));
    emit selectedBoundsChanged();
    emit segmentsModified();
}

void SegmentModel::setSegmentStart(int index, double startSec, double maxDuration) {
    if (index < 0 || index >= segments_.size()) return;
    auto& seg = segments_[index];
    double s = std::max(0.0, startSec);
    if (maxDuration > 0.1) s = std::min(s, maxDuration - 0.1);
    seg.startSeconds = s;
    if (seg.endSeconds <= seg.startSeconds + 0.1) {
        double nextEnd = seg.startSeconds + 0.1;
        if (maxDuration > 0.0) nextEnd = std::min(nextEnd, maxDuration);
        seg.endSeconds = nextEnd;
    }
    QModelIndex mi = createIndex(index, 0);
    emit dataChanged(mi, mi);
    if (index == selectedIndex_) emit selectedBoundsChanged();
    emit segmentsModified();
}

void SegmentModel::setSegmentEnd(int index, double endSec, double maxDuration) {
    if (index < 0 || index >= segments_.size()) return;
    auto& seg = segments_[index];
    double clamped = maxDuration > 0 ? std::min(endSec, maxDuration) : endSec;
    seg.endSeconds = std::max(seg.startSeconds + 0.1, clamped);
    QModelIndex mi = createIndex(index, 0);
    emit dataChanged(mi, mi);
    if (index == selectedIndex_) emit selectedBoundsChanged();
    emit segmentsModified();
}

void SegmentModel::setSegmentBounds(int index, double startSec, double endSec) {
    if (index < 0 || index >= segments_.size()) return;
    auto& seg = segments_[index];
    seg.startSeconds = std::max(0.0, startSec);
    seg.endSeconds = std::max(seg.startSeconds + 0.1, endSec);
    QModelIndex mi = createIndex(index, 0);
    emit dataChanged(mi, mi);
    if (index == selectedIndex_) emit selectedBoundsChanged();
    emit segmentsModified();
}

void SegmentModel::setSegmentName(int index, const QString& name) {
    if (index < 0 || index >= segments_.size()) return;
    segments_[index].name = name;
    QModelIndex mi = createIndex(index, 0);
    emit dataChanged(mi, mi);
    emit segmentsModified();
}

void SegmentModel::toggleSegmentEnabled(int index) {
    if (index < 0 || index >= segments_.size()) return;
    segments_[index].enabled = !segments_[index].enabled;
    QModelIndex mi = createIndex(index, 0);
    emit dataChanged(mi, mi);
    emit segmentsModified();
}

QVariantList SegmentModel::toVariantList() const {
    QVariantList list;
    list.reserve(segments_.size());
    for (const auto& s : segments_) {
        QVariantMap m;
        m["name"] = s.name;
        m["start"] = s.startSeconds;
        m["end"] = s.endSeconds;
        m["enabled"] = s.enabled;
        m["color"] = s.color;
        list.push_back(m);
    }
    return list;
}

QString SegmentModel::formatTime(double seconds) {
    if (!std::isfinite(seconds) || seconds < 0) seconds = 0;
    const qint64 totalMs = static_cast<qint64>(std::llround(seconds * 1000.0));
    const qint64 ms = totalMs % 1000;
    const qint64 totalSec = totalMs / 1000;
    const qint64 sec = totalSec % 60;
    const qint64 min = (totalSec / 60) % 60;
    const qint64 hr = totalSec / 3600;
    return QString("%1:%2:%3.%4")
        .arg(hr, 2, 10, QChar('0'))
        .arg(min, 2, 10, QChar('0'))
        .arg(sec, 2, 10, QChar('0'))
        .arg(ms, 3, 10, QChar('0'));
}
