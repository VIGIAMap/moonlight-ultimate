#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

class LocalGameLibrary : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QVariantList games READ games NOTIFY gamesChanged)
    Q_PROPERTY(bool scanning READ isScanning NOTIFY scanningChanged)
    Q_PROPERTY(int gameCount READ gameCount NOTIFY gamesChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)

public:
    explicit LocalGameLibrary(QObject* parent = nullptr);

    QVariantList games() const { return m_games; }
    bool isScanning() const { return m_scanning; }
    int gameCount() const { return m_games.size(); }
    QString statusText() const { return m_statusText; }

    Q_INVOKABLE void scanGames();
    Q_INVOKABLE bool launchGame(const QString& launchTarget, const QString& gameName);
    void applyScanResults(const QVariantList& results);

signals:
    void gamesChanged();
    void scanningChanged();
    void statusTextChanged();

private:
    QVariantList m_games;
    bool m_scanning = false;
    QString m_statusText;
};
