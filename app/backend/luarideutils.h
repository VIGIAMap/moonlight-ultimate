#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

namespace LuarIdeUtils {

constexpr int kMaxHttpRequestBytes = 4096;

inline bool isValidIdePin(const QString& pin)
{
    if (pin.size() != 6) {
        return false;
    }
    for (int i = 0; i < 6; ++i) {
        const ushort ch = pin.at(i).unicode();
        if (ch < '0' || ch > '9') {
            return false;
        }
    }
    return true;
}

inline bool isKnownIdeId(const QString& id)
{
    const QString lower = id.trimmed().toLower();
    return lower == QLatin1String("antigravity") ||
           lower == QLatin1String("vscode") ||
           lower == QLatin1String("cursor") ||
           lower == QLatin1String("windsurf") ||
           lower == QLatin1String("visualstudio") ||
           lower == QLatin1String("idea") ||
           lower == QLatin1String("pycharm") ||
           lower == QLatin1String("webstorm") ||
           lower == QLatin1String("rider");
}

inline QString classifyWindowCategory(const QString& processName, const QString& title)
{
    const QString proc = processName.trimmed().toLower();
    const QString ttl = title.trimmed().toLower();

    static const QStringList ideHints = {
        QStringLiteral("antigravity"),
        QStringLiteral("cursor"),
        QStringLiteral("windsurf"),
        QStringLiteral("devenv"),
        QStringLiteral("visual studio code"),
        QStringLiteral("pycharm"),
        QStringLiteral("webstorm"),
        QStringLiteral("rider"),
        QStringLiteral("intellij"),
        QStringLiteral("idea64")
    };
    if (proc == QLatin1String("code") || proc == QLatin1String("code.exe") ||
        proc == QLatin1String("idea") || proc == QLatin1String("idea.exe")) {
        return QStringLiteral("ide");
    }
    for (const QString& hint : ideHints) {
        if (proc.contains(hint) || ttl.contains(hint)) {
            return QStringLiteral("ide");
        }
    }

    static const QStringList terminalHints = {
        QStringLiteral("windowsterminal"),
        QStringLiteral("powershell"),
        QStringLiteral("pwsh"),
        QStringLiteral("alacritty"),
        QStringLiteral("wezterm"),
        QStringLiteral("bash")
    };
    if (proc == QLatin1String("wt") || proc == QLatin1String("wt.exe") ||
        proc == QLatin1String("cmd") || proc == QLatin1String("cmd.exe")) {
        return QStringLiteral("terminal");
    }
    for (const QString& hint : terminalHints) {
        if (proc.contains(hint)) {
            return QStringLiteral("terminal");
        }
    }

    static const QStringList browserHints = {
        QStringLiteral("chrome"),
        QStringLiteral("msedge"),
        QStringLiteral("firefox"),
        QStringLiteral("brave"),
        QStringLiteral("opera"),
        QStringLiteral("vivaldi")
    };
    for (const QString& hint : browserHints) {
        if (proc.contains(hint)) {
            return QStringLiteral("browser");
        }
    }

    return QStringLiteral("app");
}

inline QString sanitizeWindowTitle(const QString& raw)
{
    QString cleaned;
    cleaned.reserve(qMin(raw.size(), 96));
    for (int i = 0; i < raw.size() && cleaned.size() < 96; ++i) {
        const QChar ch = raw.at(i);
        if (ch.unicode() >= 0x20 && ch.unicode() != 0x7F) {
            cleaned.append(ch);
        }
    }
    return cleaned.trimmed();
}

inline bool parseHttpRequestLine(const QByteArray& rawRequest,
                                 QByteArray& outMethod,
                                 QByteArray& outPath,
                                 QByteArray& outPinHeader,
                                 QByteArray& outBody)
{
    outMethod.clear();
    outPath.clear();
    outPinHeader.clear();
    outBody.clear();

    if (rawRequest.isEmpty() || rawRequest.size() > kMaxHttpRequestBytes) {
        return false;
    }
    const int headerEnd = rawRequest.indexOf("\r\n\r\n");
    if (headerEnd <= 0) {
        return false;
    }

    const QByteArray headerBlock = rawRequest.left(headerEnd);
    outBody = rawRequest.mid(headerEnd + 4);

    const QList<QByteArray> lines = headerBlock.split('\n');
    if (lines.isEmpty()) {
        return false;
    }
    const QList<QByteArray> reqParts = lines.first().trimmed().split(' ');
    if (reqParts.size() < 2) {
        return false;
    }
    outMethod = reqParts.at(0).trimmed().toUpper();
    outPath = reqParts.at(1).trimmed();
    if (outMethod.isEmpty() || !outPath.startsWith('/')) {
        return false;
    }

    for (int i = 1; i < lines.size(); ++i) {
        const QByteArray line = lines.at(i).trimmed();
        const int colon = line.indexOf(':');
        if (colon <= 0) {
            continue;
        }
        const QByteArray name = line.left(colon).trimmed().toLower();
        if (name == "x-luar-ide-pin") {
            outPinHeader = line.mid(colon + 1).trimmed();
            break;
        }
    }
    return true;
}

} // namespace LuarIdeUtils
