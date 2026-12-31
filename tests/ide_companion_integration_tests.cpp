#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDebug>
#include <QEventLoop>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QSettings>
#include <QSslSocket>
#include <QString>
#include <QTcpSocket>
#include <QTimer>
#include <QVariantMap>

#include "../app/backend/idecompanion.h"
#include "../app/backend/luarideutils.h"

namespace {

int g_failures = 0;

void check(bool condition, const char* expr, int line)
{
    if (!condition) {
        qCritical().noquote() << QStringLiteral("FAIL [line %1]: %2").arg(line).arg(QString::fromLatin1(expr));
        ++g_failures;
    }
}

#define CHECK(expr) check((expr), #expr, __LINE__)

struct HttpResponse
{
    int statusCode = 0;
    QByteArray body;
    QJsonObject json;
    QString peerCertFingerprint;
    bool tlsEncrypted = false;
};

void pumpEvents(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

HttpResponse sendTlsHttp(quint16 port, const QByteArray& rawRequest,
                         const QString& expectedFingerprint = QString())
{
    HttpResponse resp;
    QSslSocket socket;
    socket.setPeerVerifyMode(QSslSocket::VerifyNone);
    QByteArray received;
    bool done = false;

    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);

    QObject::connect(&socket, &QSslSocket::encrypted, &socket, [&]() {
        resp.tlsEncrypted = true;
        const QSslCertificate peer = socket.peerCertificate();
        if (!peer.isNull()) {
            resp.peerCertFingerprint = QString::fromLatin1(
                QCryptographicHash::hash(peer.toDer(), QCryptographicHash::Sha256).toHex());
        }
        if (!expectedFingerprint.isEmpty() && resp.peerCertFingerprint != expectedFingerprint) {
            socket.abort();
            done = true;
            loop.quit();
            return;
        }
        socket.write(rawRequest);
        socket.flush();
    });
    QObject::connect(&socket, &QSslSocket::readyRead, &socket, [&socket, &received]() {
        received.append(socket.readAll());
    });
    QObject::connect(&socket, &QSslSocket::disconnected, &loop, [&loop, &done]() {
        done = true;
        loop.quit();
    });
    QObject::connect(&socket, &QSslSocket::sslErrors, &socket, [&socket](const QList<QSslError>&) {
        socket.ignoreSslErrors();
    });
    QObject::connect(&timeout, &QTimer::timeout, &loop, [&loop, &socket]() {
        socket.abort();
        loop.quit();
    });

    timeout.start(4000);
    socket.connectToHostEncrypted(QHostAddress(QHostAddress::LocalHost).toString(), port);
    if (!done) {
        loop.exec();
    }

    const int headerEnd = received.indexOf("\r\n\r\n");
    if (headerEnd > 0) {
        const QByteArray statusLine = received.left(received.indexOf("\r\n"));
        const QList<QByteArray> parts = statusLine.split(' ');
        if (parts.size() >= 2) {
            resp.statusCode = parts.at(1).toInt();
        }
        resp.body = received.mid(headerEnd + 4);
        const QJsonDocument doc = QJsonDocument::fromJson(resp.body);
        if (doc.isObject()) {
            resp.json = doc.object();
        }
    }
    return resp;
}

QByteArray buildSignedRequest(const QByteArray& method,
                              const QByteArray& path,
                              const QString& sessionId,
                              const QByteArray& sessionSecretHex,
                              qint64 timestampSec,
                              const QByteArray& nonceHex,
                              const QByteArray& body)
{
    const QByteArray ts = QByteArray::number(timestampSec);
    const QByteArray sig = LuarIdeUtils::computeRequestSignatureHex(
        sessionSecretHex, method, path, ts, nonceHex, body);
    QByteArray req;
    req.append(method + " " + path + " HTTP/1.1\r\n");
    req.append("Host: 127.0.0.1\r\n");
    req.append("X-Luar-Ide-Protocol: 2\r\n");
    req.append("X-Luar-Ide-Session: " + sessionId.toLatin1() + "\r\n");
    req.append("X-Luar-Ide-Timestamp: " + ts + "\r\n");
    req.append("X-Luar-Ide-Nonce: " + nonceHex + "\r\n");
    req.append("X-Luar-Ide-Signature: " + sig + "\r\n");
    if (!body.isEmpty()) {
        req.append("Content-Type: application/json\r\n");
        req.append("Content-Length: " + QByteArray::number(body.size()) + "\r\n");
    }
    req.append("\r\n");
    req.append(body);
    return req;
}

struct SessionCreds
{
    bool ok = false;
    QString sessionId;
    QByteArray sessionSecret;
    QString certFingerprint;
};

SessionCreds authenticateV2(quint16 port, const QString& pin)
{
    SessionCreds creds;
    const HttpResponse ch = sendTlsHttp(port, "GET /challenge HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
    if (ch.statusCode != 200 || !ch.tlsEncrypted) {
        return creds;
    }
    const QString challengeId = ch.json.value(QStringLiteral("challengeId")).toString();
    const QString nonce = ch.json.value(QStringLiteral("nonce")).toString();
    const QByteArray salt = ch.json.value(QStringLiteral("salt")).toString().toLatin1();
    const int iterations = ch.json.value(QStringLiteral("kdfIterations")).toInt(100000);
    const QString certFp = ch.json.value(QStringLiteral("certFingerprint")).toString();
    if (certFp != ch.peerCertFingerprint) {
        return creds;
    }

    const QByteArray proof = LuarIdeUtils::computeChallengeProofV2Hex(
        pin, salt, iterations, challengeId, nonce, certFp);
    const QByteArray body = QJsonDocument(QJsonObject{
        { QStringLiteral("challengeId"), challengeId },
        { QStringLiteral("proof"), QString::fromLatin1(proof) }
    }).toJson(QJsonDocument::Compact);

    const HttpResponse auth = sendTlsHttp(
        port,
        "POST /auth HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: " +
            QByteArray::number(body.size()) + "\r\n\r\n" + body,
        certFp);
    if (auth.statusCode == 200) {
        creds.ok = true;
        creds.sessionId = auth.json.value(QStringLiteral("sessionId")).toString();
        creds.sessionSecret = auth.json.value(QStringLiteral("sessionSecret")).toString().toLatin1();
        creds.certFingerprint = certFp;
    }
    return creds;
}

class FakeIdeSystemBackend final : public IdeCompanion::IdeSystemBackend
{
public:
    QVariantList ides;
    QVariantList windows;
    QString lastLaunchedExe;
    QStringList lastLaunchedArgs;
    QHash<QString, QString> focusErrorByHwnd;

    QVariantList scanInstalledIdes(const QSet<QString>& runningIdeIds,
                                   const QHash<QString, QString>&) const override
    {
        QVariantList out;
        for (const QVariant& item : ides) {
            QVariantMap m = item.toMap();
            m.insert(QStringLiteral("running"), runningIdeIds.contains(m.value(QStringLiteral("id")).toString()));
            out.append(m);
        }
        return out;
    }

    QVariantList scanOpenWindows() const override
    {
        return windows;
    }

    IdeCompanion::FocusOutcome focusWindow(const QString& hwndDecimal,
                                           const QVariantList& currentWindows) override
    {
        IdeCompanion::FocusOutcome out;
        bool exists = false;
        for (const QVariant& item : currentWindows) {
            if (item.toMap().value(QStringLiteral("hwnd")).toString() == hwndDecimal) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            out.errorCode = QStringLiteral("window_closed");
            return out;
        }
        if (focusErrorByHwnd.contains(hwndDecimal)) {
            out.errorCode = focusErrorByHwnd.value(hwndDecimal);
            return out;
        }
        out.ok = true;
        return out;
    }

    bool launchExecutable(const QString& exePath, const QStringList& args) override
    {
        lastLaunchedExe = exePath;
        lastLaunchedArgs = args;
        return true;
    }
};

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("LuarPlayTest"));
    QCoreApplication::setApplicationName(QStringLiteral("IdeCompanionIntegrationTest"));
    Q_UNUSED(app);

    CHECK(QSslSocket::supportsSsl());

    const QString kTestPin = QStringLiteral("482913");

    // Server 1: Full TLS 1.2+ + PBKDF2 channel-bound auth, replay, logout, CSRF, FakeBackend
    {
        IdeCompanion server;
        server.setOverridePbkdf2IterationsForTest(1000);
        server.setPairingPinForTest(kTestPin);

        // Verify zero plaintext PIN written to QSettings
        server.regeneratePin();
        {
            QSettings st;
            st.beginGroup(QStringLiteral("LuarPlayExperimental"));
            CHECK(!st.contains(QStringLiteral("idePairingPin")));
            st.endGroup();
        }
        server.setPairingPinForTest(kTestPin);

        FakeIdeSystemBackend fakeBackend;
        fakeBackend.ides = {
            QVariantMap{
                { QStringLiteral("id"), QStringLiteral("vscode") },
                { QStringLiteral("name"), QStringLiteral("Visual Studio Code") },
                { QStringLiteral("family"), QStringLiteral("electron") },
                { QStringLiteral("path"), QStringLiteral("/fake/Code.exe") },
                { QStringLiteral("version"), QStringLiteral("1.99.0") }
            }
        };
        fakeBackend.windows = {
            QVariantMap{
                { QStringLiteral("hwnd"), QStringLiteral("1001") },
                { QStringLiteral("pid"), 4001 },
                { QStringLiteral("title"), QStringLiteral("projA - Visual Studio Code") },
                { QStringLiteral("process"), QStringLiteral("Code.exe") },
                { QStringLiteral("category"), QStringLiteral("ide") },
                { QStringLiteral("ideId"), QStringLiteral("vscode") },
                { QStringLiteral("monitor"), 1 },
                { QStringLiteral("dpi"), 120 },
                { QStringLiteral("scalePercent"), 125 }
            },
            QVariantMap{
                { QStringLiteral("hwnd"), QStringLiteral("1002") },
                { QStringLiteral("pid"), 4002 },
                { QStringLiteral("title"), QStringLiteral("projB - Visual Studio Code") },
                { QStringLiteral("process"), QStringLiteral("Code.exe") },
                { QStringLiteral("category"), QStringLiteral("ide") },
                { QStringLiteral("ideId"), QStringLiteral("vscode") },
                { QStringLiteral("monitor"), 2 },
                { QStringLiteral("elevated"), true }
            },
            QVariantMap{
                { QStringLiteral("hwnd"), QStringLiteral("1003") },
                { QStringLiteral("pid"), 4003 },
                { QStringLiteral("title"), QStringLiteral("Blocked - Cursor") },
                { QStringLiteral("process"), QStringLiteral("Cursor.exe") },
                { QStringLiteral("category"), QStringLiteral("ide") },
                { QStringLiteral("ideId"), QStringLiteral("cursor") },
                { QStringLiteral("monitor"), 1 }
            }
        };
        fakeBackend.focusErrorByHwnd.insert(QStringLiteral("1002"), QStringLiteral("elevated_window_requires_admin"));
        fakeBackend.focusErrorByHwnd.insert(QStringLiteral("1003"), QStringLiteral("focus_blocked_by_os"));
        server.setSystemBackendForTest(&fakeBackend);

        CHECK(server.startServerOnPort(0, QHostAddress::LocalHost));
        const quint16 port = server.serverPort();
        CHECK(port > 0);
        CHECK(server.isTlsEnabled());
        CHECK(LuarIdeUtils::isValidSha256Hex(server.certFingerprint().toLatin1()));

        // 0. Plaintext HTTP client cannot talk to TLS server (no valid HTTP response)
        {
            QTcpSocket plain;
            plain.connectToHost(QHostAddress::LocalHost, port);
            plain.waitForConnected(1000);
            plain.write("GET /challenge HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
            plain.flush();
            plain.waitForReadyRead(400);
            const QByteArray raw = plain.readAll();
            CHECK(!raw.startsWith("HTTP/1.1 200"));
            plain.abort();
        }

        // 1. Legacy v1 denied by default with 426 Upgrade Required
        const HttpResponse v1Blocked = sendTlsHttp(
            port, "GET /status HTTP/1.1\r\nHost: 127.0.0.1\r\nX-Luar-Ide-Pin: 482913\r\n\r\n");
        CHECK(v1Blocked.statusCode == 426);
        CHECK(v1Blocked.json.value(QStringLiteral("error")).toString() == QStringLiteral("protocol_upgrade_required"));

        // 2. Origin header (CSRF / DNS rebinding) rejected with 400
        const HttpResponse csrfBlocked = sendTlsHttp(
            port, "GET /challenge HTTP/1.1\r\nHost: 127.0.0.1\r\nOrigin: https://evil.example\r\n\r\n");
        CHECK(csrfBlocked.statusCode == 400);

        // 3. Channel-binding check: wrong certFingerprint in proof is rejected (403 invalid_pin)
        {
            const HttpResponse ch = sendTlsHttp(port, "GET /challenge HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
            CHECK(ch.statusCode == 200);
            CHECK(ch.tlsEncrypted);
            CHECK(ch.json.value(QStringLiteral("kdf")).toString() == QStringLiteral("pbkdf2-sha256"));
            CHECK(ch.json.value(QStringLiteral("certFingerprint")).toString() == ch.peerCertFingerprint);
            const QByteArray wrongFpProof = LuarIdeUtils::computeChallengeProofV2Hex(
                kTestPin,
                ch.json.value(QStringLiteral("salt")).toString().toLatin1(),
                ch.json.value(QStringLiteral("kdfIterations")).toInt(1000),
                ch.json.value(QStringLiteral("challengeId")).toString(),
                ch.json.value(QStringLiteral("nonce")).toString(),
                QString(64, QLatin1Char('0')));
            const QByteArray body = QJsonDocument(QJsonObject{
                { QStringLiteral("challengeId"), ch.json.value(QStringLiteral("challengeId")).toString() },
                { QStringLiteral("proof"), QString::fromLatin1(wrongFpProof) }
            }).toJson(QJsonDocument::Compact);
            const HttpResponse badBind = sendTlsHttp(
                port, "POST /auth HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: " +
                          QByteArray::number(body.size()) + "\r\n\r\n" + body);
            CHECK(badBind.statusCode == 403);
            CHECK(badBind.json.value(QStringLiteral("error")).toString() == QStringLiteral("invalid_pin"));
        }

        // 4. Legacy v1 allowed only when explicitly enabled
        server.setAllowLegacyPinAuth(true);
        const HttpResponse v1Allowed = sendTlsHttp(
            port, "GET /status HTTP/1.1\r\nHost: 127.0.0.1\r\nX-Luar-Ide-Pin: 482913\r\n\r\n");
        CHECK(v1Allowed.statusCode == 200);
        CHECK(v1Allowed.json.value(QStringLiteral("protocol")).toInt() == 1);
        CHECK(v1Allowed.json.value(QStringLiteral("upgradeRecommended")).toBool());
        server.setAllowLegacyPinAuth(false);

        // 5. Full TLS + PBKDF2 challenge + single-use replay rejection
        const HttpResponse ch = sendTlsHttp(port, "GET /challenge HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
        CHECK(ch.statusCode == 200);
        const QString cid = ch.json.value(QStringLiteral("challengeId")).toString();
        const QString cnonce = ch.json.value(QStringLiteral("nonce")).toString();
        const QByteArray salt = ch.json.value(QStringLiteral("salt")).toString().toLatin1();
        const int iters = ch.json.value(QStringLiteral("kdfIterations")).toInt(1000);
        const QString certFp = ch.json.value(QStringLiteral("certFingerprint")).toString();
        const QByteArray goodProof = LuarIdeUtils::computeChallengeProofV2Hex(
            kTestPin, salt, iters, cid, cnonce, certFp);
        const QByteArray authBody = QJsonDocument(QJsonObject{
            { QStringLiteral("challengeId"), cid },
            { QStringLiteral("proof"), QString::fromLatin1(goodProof) }
        }).toJson(QJsonDocument::Compact);
        const QByteArray authReq = "POST /auth HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: " +
                                   QByteArray::number(authBody.size()) + "\r\n\r\n" + authBody;
        const HttpResponse authOk = sendTlsHttp(port, authReq, certFp);
        CHECK(authOk.statusCode == 200);
        const QString sid = authOk.json.value(QStringLiteral("sessionId")).toString();
        const QByteArray ssec = authOk.json.value(QStringLiteral("sessionSecret")).toString().toLatin1();
        CHECK(server.activeSessionCount() == 1);

        const HttpResponse chReplay = sendTlsHttp(port, authReq, certFp);
        CHECK(chReplay.statusCode == 403);

        // 6. Signed v2 /status verifies runningCount, version, dpi, scalePercent
        const qint64 nowSec = QDateTime::currentSecsSinceEpoch();
        const QByteArray n1 = "0102030405060708090a0b0c0d0e0f10";
        const HttpResponse statusOk = sendTlsHttp(
            port, buildSignedRequest("GET", "/status", sid, ssec, nowSec, n1, QByteArray()), certFp);
        CHECK(statusOk.statusCode == 200);
        CHECK(statusOk.json.value(QStringLiteral("tls")).toBool());
        const QJsonArray idesArr = statusOk.json.value(QStringLiteral("ides")).toArray();
        CHECK(idesArr.size() == 1);
        CHECK(idesArr.at(0).toObject().value(QStringLiteral("runningCount")).toInt() == 2);
        CHECK(idesArr.at(0).toObject().value(QStringLiteral("version")).toString() == QStringLiteral("1.99.0"));

        // Replay nonce + stale timestamp
        const HttpResponse nonceReplay = sendTlsHttp(
            port, buildSignedRequest("GET", "/status", sid, ssec, nowSec, n1, QByteArray()), certFp);
        CHECK(nonceReplay.statusCode == 401);
        CHECK(nonceReplay.json.value(QStringLiteral("error")).toString() == QStringLiteral("replay_detected"));

        const HttpResponse staleTs = sendTlsHttp(
            port, buildSignedRequest("GET", "/status", sid, ssec, nowSec - 120,
                                     "1112131415161718191a1b1c1d1e1f20", QByteArray()), certFp);
        CHECK(staleTs.statusCode == 401);
        CHECK(staleTs.json.value(QStringLiteral("error")).toString() == QStringLiteral("timestamp_out_of_range"));

        // 7. FakeBackend scenarios: multi-window reuse, projectPath, elevated, focus_blocked, closed
        const HttpResponse reuseVscode = sendTlsHttp(
            port, buildSignedRequest("POST", "/launch", sid, ssec, nowSec,
                                     "2122232425262728292a2b2c2d2e2f31",
                                     "{\"id\":\"vscode\"}"), certFp);
        CHECK(reuseVscode.statusCode == 200);
        CHECK(reuseVscode.json.value(QStringLiteral("action")).toString() == QStringLiteral("focused_existing"));
        CHECK(reuseVscode.json.value(QStringLiteral("matchingWindows")).toArray().size() == 2);

        const HttpResponse badProj = sendTlsHttp(
            port, buildSignedRequest("POST", "/launch", sid, ssec, nowSec,
                                     "2122232425262728292a2b2c2d2e2f32",
                                     "{\"id\":\"vscode\",\"projectPath\":\"--exec=calc\"}"), certFp);
        CHECK(badProj.statusCode == 400);
        CHECK(badProj.json.value(QStringLiteral("error")).toString() == QStringLiteral("invalid_project_path"));

        const HttpResponse launchProj = sendTlsHttp(
            port, buildSignedRequest("POST", "/launch", sid, ssec, nowSec,
                                     "2122232425262728292a2b2c2d2e2f33",
                                     "{\"id\":\"vscode\",\"projectPath\":\"C:/work/app\"}"), certFp);
        CHECK(launchProj.statusCode == 200);
        CHECK(launchProj.json.value(QStringLiteral("action")).toString() == QStringLiteral("launched_project"));
        CHECK(fakeBackend.lastLaunchedArgs == QStringList{ QStringLiteral("C:/work/app") });

        const HttpResponse elevatedFocus = sendTlsHttp(
            port, buildSignedRequest("POST", "/focus", sid, ssec, nowSec,
                                     "2122232425262728292a2b2c2d2e2f34",
                                     "{\"hwnd\":\"1002\"}"), certFp);
        CHECK(elevatedFocus.statusCode == 409);
        CHECK(elevatedFocus.json.value(QStringLiteral("error")).toString() == QStringLiteral("elevated_window_requires_admin"));

        const HttpResponse blockedFocus = sendTlsHttp(
            port, buildSignedRequest("POST", "/focus", sid, ssec, nowSec,
                                     "2122232425262728292a2b2c2d2e2f35",
                                     "{\"hwnd\":\"1003\"}"), certFp);
        CHECK(blockedFocus.statusCode == 409);
        CHECK(blockedFocus.json.value(QStringLiteral("error")).toString() == QStringLiteral("focus_blocked_by_os"));

        const HttpResponse badWin = sendTlsHttp(
            port, buildSignedRequest("POST", "/focus", sid, ssec, nowSec,
                                     "4142434445464748494a4b4c4d4e4f50",
                                     "{\"hwnd\":\"999999\"}"), certFp);
        CHECK(badWin.statusCode == 404);
        CHECK(badWin.json.value(QStringLiteral("error")).toString() == QStringLiteral("window_closed"));

        // 8. Disallowed IDE & uninstalled IDE
        CHECK(sendTlsHttp(
            port, buildSignedRequest("POST", "/launch", sid, ssec, nowSec,
                                     "2122232425262728292a2b2c2d2e2f30",
                                     "{\"id\":\"cmd.exe\"}"), certFp).statusCode == 400);
        const HttpResponse missingIde = sendTlsHttp(
            port, buildSignedRequest("POST", "/launch", sid, ssec, nowSec,
                                     "3132333435363738393a3b3c3d3e3f40",
                                     "{\"id\":\"visualstudio\"}"), certFp);
        CHECK(missingIde.statusCode == 404);
        CHECK(missingIde.json.value(QStringLiteral("error")).toString() == QStringLiteral("ide_not_installed"));

        // 9. Malformed, oversized (>4KB), unsupported method DELETE
        CHECK(sendTlsHttp(port, "GARBAGE\r\n\r\n").statusCode == 400);
        CHECK(sendTlsHttp(port, "GET /status HTTP/1.1\r\nX-Pad: " + QByteArray(4500, 'A') + "\r\n\r\n").statusCode == 413);
        CHECK(sendTlsHttp(port, "DELETE /status HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n").statusCode == 405);

        // 10. Per-peer connection cap recovery
        QList<QTcpSocket*> sockets;
        for (int i = 0; i < 10; ++i) {
            auto* s = new QTcpSocket();
            s->connectToHost(QHostAddress::LocalHost, port);
            sockets.append(s);
        }
        pumpEvents(120);
        for (QTcpSocket* s : sockets) {
            s->abort();
            delete s;
        }
        pumpEvents(80);

        const HttpResponse afterBurst = sendTlsHttp(
            port, buildSignedRequest("GET", "/status", sid, ssec,
                                     QDateTime::currentSecsSinceEpoch(),
                                     "5152535455565758595a5b5c5d5e5f60", QByteArray()), certFp);
        CHECK(afterBurst.statusCode == 200);

        // 11. Explicit POST /logout revokes caller session immediately
        const HttpResponse logoutResp = sendTlsHttp(
            port, buildSignedRequest("POST", "/logout", sid, ssec,
                                     QDateTime::currentSecsSinceEpoch(),
                                     "6162636465666768696a6b6c6d6e6f70", QByteArray()), certFp);
        CHECK(logoutResp.statusCode == 200);
        CHECK(logoutResp.json.value(QStringLiteral("revoked")).toBool());
        CHECK(server.activeSessionCount() == 0);

        const HttpResponse afterLogout = sendTlsHttp(
            port, buildSignedRequest("GET", "/status", sid, ssec,
                                     QDateTime::currentSecsSinceEpoch(),
                                     "6162636465666768696a6b6c6d6e6f71", QByteArray()), certFp);
        CHECK(afterLogout.statusCode == 401);
        CHECK(afterLogout.json.value(QStringLiteral("error")).toString() == QStringLiteral("session_expired"));

        server.stopServer();
    }

    // Server 2: Session expiration test (TTL = 1s)
    {
        IdeCompanion expServer;
        expServer.setOverridePbkdf2IterationsForTest(1000);
        expServer.setPairingPinForTest(kTestPin);
        expServer.setOverrideSessionTtlSeconds(1);
        CHECK(expServer.startServerOnPort(0, QHostAddress::LocalHost));
        const quint16 port = expServer.serverPort();

        const SessionCreds creds = authenticateV2(port, kTestPin);
        CHECK(creds.ok);
        pumpEvents(1250);

        const HttpResponse expired = sendTlsHttp(
            port, buildSignedRequest("GET", "/status", creds.sessionId, creds.sessionSecret,
                                     QDateTime::currentSecsSinceEpoch(),
                                     "7172737475767778797a7b7c7d7e7f80", QByteArray()),
            creds.certFingerprint);
        CHECK(expired.statusCode == 401);
        CHECK(expired.json.value(QStringLiteral("error")).toString() == QStringLiteral("session_expired"));
        expServer.stopServer();
    }

    // Server 3: Consistent lockout (429 + retryAfterSec) on invalid challengeId failures
    {
        IdeCompanion rateServer;
        rateServer.setOverridePbkdf2IterationsForTest(1000);
        rateServer.setPairingPinForTest(kTestPin);
        CHECK(rateServer.startServerOnPort(0, QHostAddress::LocalHost));
        const quint16 port = rateServer.serverPort();

        HttpResponse lastResp;
        for (int attempt = 0; attempt < 5; ++attempt) {
            const QByteArray body = QJsonDocument(QJsonObject{
                { QStringLiteral("challengeId"), QStringLiteral("nonexistent-id") },
                { QStringLiteral("proof"), QString(64, QLatin1Char('a')) }
            }).toJson(QJsonDocument::Compact);
            lastResp = sendTlsHttp(
                port, "POST /auth HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: " +
                          QByteArray::number(body.size()) + "\r\n\r\n" + body);
        }
        CHECK(lastResp.statusCode == 429);
        CHECK(lastResp.json.value(QStringLiteral("error")).toString() == QStringLiteral("locked_out"));
        CHECK(lastResp.json.value(QStringLiteral("retryAfterSec")).toInt() >= 1);

        const HttpResponse locked = sendTlsHttp(port, "GET /challenge HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
        CHECK(locked.statusCode == 429);
        CHECK(locked.json.value(QStringLiteral("error")).toString() == QStringLiteral("locked_out"));
        rateServer.stopServer();
    }

    // Server 4: Strict TLS fail-closed & certificate substitution tests
    {
        IdeCompanion failClosedServer;
        failClosedServer.setOverridePbkdf2IterationsForTest(1000);
        failClosedServer.setPairingPinForTest(kTestPin);

        // 4a. Certificate creation failure prevents server startup completely (no plaintext fallback)
        failClosedServer.setForceTlsIdentityFailureForTest(true);
        failClosedServer.regenerateTlsCertificate();
        CHECK(!failClosedServer.isTlsEnabled());
        CHECK(failClosedServer.certFingerprint().isEmpty());
        CHECK(!failClosedServer.startServerOnPort(0, QHostAddress::LocalHost));
        CHECK(!failClosedServer.isListening());
        CHECK(failClosedServer.serverPort() == 0);
        CHECK(failClosedServer.statusText().contains(QStringLiteral("TLS")));

        // 4b. Recovering certificate creation allows TLS server to start cleanly
        failClosedServer.setForceTlsIdentityFailureForTest(false);
        CHECK(failClosedServer.startServerOnPort(0, QHostAddress::LocalHost));
        CHECK(failClosedServer.isListening());
        CHECK(failClosedServer.isTlsEnabled());
        const quint16 port = failClosedServer.serverPort();
        const QString firstFp = failClosedServer.certFingerprint();
        CHECK(LuarIdeUtils::isValidSha256Hex(firstFp.toLatin1()));
        const SessionCreds c1 = authenticateV2(port, kTestPin);
        CHECK(c1.ok);
        CHECK(c1.certFingerprint == firstFp);

        // 4c. Certificate rotation invalidates old pinned fingerprint & revokes sessions
        failClosedServer.regenerateTlsCertificate();
        const QString secondFp = failClosedServer.certFingerprint();
        CHECK(LuarIdeUtils::isValidSha256Hex(secondFp.toLatin1()));
        CHECK(secondFp != firstFp);
        CHECK(failClosedServer.activeSessionCount() == 0);
        CHECK(failClosedServer.startServerOnPort(0, QHostAddress::LocalHost));
        const HttpResponse oldPinRejected = sendTlsHttp(
            failClosedServer.serverPort(),
            "GET /challenge HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n",
            firstFp);
        CHECK(oldPinRejected.statusCode == 0);

        // 4d. Failing renewal stops the server fail-closed rather than serving plaintext
        failClosedServer.setForceTlsIdentityFailureForTest(true);
        failClosedServer.regenerateTlsCertificate();
        CHECK(!failClosedServer.isListening());
        CHECK(!failClosedServer.isTlsEnabled());
        CHECK(failClosedServer.serverPort() == 0);
        CHECK(failClosedServer.activeSessionCount() == 0);
        CHECK(failClosedServer.statusText().contains(QStringLiteral("TLS")));
    }

    if (g_failures > 0) {
        qCritical().noquote() << QStringLiteral("IDE Companion integration tests FAILED (%1 failure(s)).").arg(g_failures);
        return 1;
    }
    qInfo().noquote() << QStringLiteral("IDE Companion integration tests PASSED.");
    return 0;
}
