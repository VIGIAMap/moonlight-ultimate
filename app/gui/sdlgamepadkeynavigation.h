#pragma once

#include <QTimer>
#include <QEvent>
#include <QHash>
#include <QPair>
#include <QString>

#include "SDL_compat.h"

#include "settings/streamingpreferences.h"

class SdlGamepadKeyNavigation : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QString promptStyle READ promptStyle NOTIFY controllerPromptChanged)
    Q_PROPERTY(QString manualPromptStyle READ manualPromptStyle WRITE setManualPromptStyle NOTIFY controllerPromptChanged)
    Q_PROPERTY(QString activeControllerName READ activeControllerName NOTIFY controllerPromptChanged)
    Q_PROPERTY(int connectedGamepadCount READ connectedGamepadCount NOTIFY controllerPromptChanged)

public:
    SdlGamepadKeyNavigation(StreamingPreferences* prefs);

    ~SdlGamepadKeyNavigation();

    Q_INVOKABLE void enable();

    Q_INVOKABLE void disable();

    Q_INVOKABLE void notifyWindowFocus(bool hasFocus);

    Q_INVOKABLE void setUiNavMode(bool settingsMode);

    Q_INVOKABLE int getConnectedGamepads();

    QString promptStyle() const;

    QString manualPromptStyle() const { return m_ManualPromptStyle; }

    Q_INVOKABLE void setManualPromptStyle(const QString& style);

    Q_INVOKABLE void cycleManualPromptStyle();

    QString activeControllerName() const { return m_ActiveControllerName; }

    int connectedGamepadCount() const { return m_Gamepads.size(); }

signals:
    void controllerPromptChanged();

private:
    void sendKey(QEvent::Type type, Qt::Key key, Qt::KeyboardModifiers modifiers = Qt::NoModifier);

    void updateTimerState();

    void pumpGamepadEvents();

    void refreshControllerPromptState();

private slots:
    void onPollingTimerFired();

private:
    StreamingPreferences* m_Prefs;
    QTimer* m_PollingTimer;
    QList<SDL_GameController*> m_Gamepads;
    QHash<QPair<SDL_JoystickID, Uint8>, QPair<Qt::Key, Qt::KeyboardModifiers>> m_ActiveButtonKeys;
    bool m_Enabled;
    bool m_UiNavMode;
    bool m_FirstPoll;
    bool m_HasFocus;
    Uint32 m_LastAxisNavigationEventTime;
    QString m_DetectedPromptStyle;
    QString m_ManualPromptStyle;
    QString m_ActiveControllerName;
};
