#pragma once

#include <QAbstractListModel>
#include <QString>
#include <QVector>

struct ClipSegment {
    QString name;
    double startSeconds = 0.0;
    double endSeconds = 0.0;
    bool enabled = true;
    QString color = "#3B82F6";

    double duration() const { return std::max(0.0, endSeconds - startSeconds); }
};

class SegmentModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(int selectedIndex READ selectedIndex WRITE setSelectedIndex NOTIFY selectedIndexChanged)
    Q_PROPERTY(double selectedStart READ selectedStart NOTIFY selectedBoundsChanged)
    Q_PROPERTY(double selectedEnd READ selectedEnd NOTIFY selectedBoundsChanged)

public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        StartRole,
        EndRole,
        DurationRole,
        EnabledRole,
        ColorRole,
        SummaryRole
    };

    explicit SegmentModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int selectedIndex() const { return selectedIndex_; }
    void setSelectedIndex(int idx);
    double selectedStart() const;
    double selectedEnd() const;

    const QVector<ClipSegment>& segments() const { return segments_; }
    QVector<ClipSegment> enabledSegments() const;

    Q_INVOKABLE void clear();
    Q_INVOKABLE int addSegment(const QString& name, double startSec, double endSec);
    Q_INVOKABLE void removeSegment(int index);
    Q_INVOKABLE void setSegmentStart(int index, double startSec, double maxDuration = 0.0);
    Q_INVOKABLE void setSegmentEnd(int index, double endSec, double maxDuration = 0.0);
    Q_INVOKABLE void setSegmentBounds(int index, double startSec, double endSec);
    Q_INVOKABLE void setSegmentName(int index, const QString& name);
    Q_INVOKABLE void toggleSegmentEnabled(int index);
    Q_INVOKABLE QVariantList toVariantList() const;

    static QString formatTime(double seconds);

signals:
    void countChanged();
    void selectedIndexChanged();
    void selectedBoundsChanged();
    void segmentsModified();

private:
    QVector<ClipSegment> segments_;
    int selectedIndex_ = -1;
    int colorCounter_ = 0;
    int nextSegmentId_ = 1;
};
