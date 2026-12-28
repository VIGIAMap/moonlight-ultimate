#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

class SystemOptimizer : public QObject
{
    Q_OBJECT

    Q_PROPERTY(bool scanning READ isScanning NOTIFY scanningChanged)
    Q_PROPERTY(bool dnsTesting READ isDnsTesting NOTIFY dnsTestingChanged)
    Q_PROPERTY(bool cleaningTemp READ isCleaningTemp NOTIFY cleaningTempChanged)
    Q_PROPERTY(bool gameBoostActive READ isGameBoostActive NOTIFY gameBoostActiveChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)

    // Dynamically detected community PC profile
    Q_PROPERTY(QString osName READ osName NOTIFY profileChanged)
    Q_PROPERTY(QString cpuName READ cpuName NOTIFY profileChanged)
    Q_PROPERTY(int cpuThreads READ cpuThreads NOTIFY profileChanged)
    Q_PROPERTY(double ramTotalGb READ ramTotalGb NOTIFY profileChanged)
    Q_PROPERTY(double ramFreeGb READ ramFreeGb NOTIFY profileChanged)
    Q_PROPERTY(QString gpuName READ gpuName NOTIFY profileChanged)
    Q_PROPERTY(QString gpuVendor READ gpuVendor NOTIFY profileChanged)
    Q_PROPERTY(QString recommendedEncoder READ recommendedEncoder NOTIFY profileChanged)
    Q_PROPERTY(bool isLaptop READ isLaptop NOTIFY profileChanged)
    Q_PROPERTY(bool onBattery READ isOnBattery NOTIFY profileChanged)
    Q_PROPERTY(QString powerPlanName READ powerPlanName NOTIFY profileChanged)
    Q_PROPERTY(QString powerPlanGuid READ powerPlanGuid NOTIFY profileChanged)
    Q_PROPERTY(QString networkType READ networkType NOTIFY profileChanged)
    Q_PROPERTY(double diskFreeGb READ diskFreeGb NOTIFY profileChanged)
    Q_PROPERTY(double diskTotalGb READ diskTotalGb NOTIFY profileChanged)
    Q_PROPERTY(double tempSizeMb READ tempSizeMb NOTIFY profileChanged)
    Q_PROPERTY(bool isWindows READ isWindows CONSTANT)
    Q_PROPERTY(bool hagsEnabled READ isHagsEnabled NOTIFY profileChanged)
    Q_PROPERTY(bool gameModeEnabled READ isGameModeEnabled NOTIFY profileChanged)
    Q_PROPERTY(bool gameDvrDisabled READ isGameDvrDisabled NOTIFY profileChanged)
    Q_PROPERTY(QString profileSummary READ profileSummary NOTIFY profileChanged)
    Q_PROPERTY(int healthScore READ healthScore NOTIFY profileChanged)
    Q_PROPERTY(QVariantList recommendations READ recommendations NOTIFY profileChanged)
    Q_PROPERTY(QVariantList dnsResults READ dnsResults NOTIFY dnsResultsChanged)

public:
    struct ProfileSnapshot {
        QString osName;
        QString cpuName;
        int cpuThreads = 0;
        double ramTotalGb = 0.0;
        double ramFreeGb = 0.0;
        QString gpuName;
        QString gpuVendor;
        QString recommendedEncoder;
        bool isLaptop = false;
        bool onBattery = false;
        QString powerPlanName;
        QString powerPlanGuid;
        QString networkType;
        double diskFreeGb = 0.0;
        double diskTotalGb = 0.0;
        double tempSizeMb = 0.0;
        bool hagsEnabled = false;
        bool gameModeEnabled = true;
        bool gameDvrDisabled = false;
    };

    explicit SystemOptimizer(QObject* parent = nullptr);
    ~SystemOptimizer() override;

    bool isScanning() const { return m_scanning; }
    bool isDnsTesting() const { return m_dnsTesting; }
    bool isCleaningTemp() const { return m_cleaningTemp; }
    bool isGameBoostActive() const { return m_gameBoostActive; }
    QString statusMessage() const { return m_statusMessage; }

    QString osName() const { return m_profile.osName; }
    QString cpuName() const { return m_profile.cpuName; }
    int cpuThreads() const { return m_profile.cpuThreads; }
    double ramTotalGb() const { return m_profile.ramTotalGb; }
    double ramFreeGb() const { return m_profile.ramFreeGb; }
    QString gpuName() const { return m_profile.gpuName; }
    QString gpuVendor() const { return m_profile.gpuVendor; }
    QString recommendedEncoder() const { return m_profile.recommendedEncoder; }
    bool isLaptop() const { return m_profile.isLaptop; }
    bool isOnBattery() const { return m_profile.onBattery; }
    QString powerPlanName() const { return m_profile.powerPlanName; }
    QString powerPlanGuid() const { return m_profile.powerPlanGuid; }
    QString networkType() const { return m_profile.networkType; }
    double diskFreeGb() const { return m_profile.diskFreeGb; }
    double diskTotalGb() const { return m_profile.diskTotalGb; }
    double tempSizeMb() const { return m_profile.tempSizeMb; }
    bool isWindows() const;
    bool isHagsEnabled() const { return m_profile.hagsEnabled; }
    bool isGameModeEnabled() const { return m_profile.gameModeEnabled; }
    bool isGameDvrDisabled() const { return m_profile.gameDvrDisabled; }
    QString profileSummary() const { return m_profileSummary; }
    int healthScore() const { return m_healthScore; }
    QVariantList recommendations() const { return m_recommendations; }
    QVariantList dnsResults() const { return m_dnsResults; }

    Q_INVOKABLE void refreshProfile();
    Q_INVOKABLE void setGameBoostActive(bool active);
    Q_INVOKABLE void toggleGameDvr();
    Q_INVOKABLE void enableWindowsGameMode();
    Q_INVOKABLE void runDnsBenchmark();
    Q_INVOKABLE void flushDnsCache();
    Q_INVOKABLE void cleanSafeTempFiles();
    Q_INVOKABLE void openRestorePointDialog();
    Q_INVOKABLE void applyAction(const QString& actionId);

    // Public so QRunnable helpers can deliver results via queued invocation
    void applyScanSnapshot(const ProfileSnapshot& snapshot);
    void applyTempCleanResult(int deletedCount, double freedMb, double remainingMb);

signals:
    void scanningChanged();
    void dnsTestingChanged();
    void cleaningTempChanged();
    void gameBoostActiveChanged();
    void statusMessageChanged();
    void profileChanged();
    void dnsResultsChanged();

private:
    void setStatusMessage(const QString& msg);
    void rebuildRecommendations();
    void restoreSavedBoostState();

    bool m_scanning = false;
    bool m_dnsTesting = false;
    bool m_cleaningTemp = false;
    bool m_gameBoostActive = false;
    QString m_statusMessage;

    ProfileSnapshot m_profile;
    QString m_profileSummary;
    int m_healthScore = 0;
    QVariantList m_recommendations;
    QVariantList m_dnsResults;

    // Saved state for 100% reversible temporary Game Boost
    bool m_hasSavedPowerPlan = false;
    QString m_savedPowerPlanGuid;
    bool m_hasSavedGameMode = false;
    bool m_savedGameModeWasSet = false;
    int m_savedGameModeValue = 1;
};
