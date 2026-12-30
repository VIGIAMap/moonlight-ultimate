#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QEventLoop>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QTcpSocket>
#include <QTimer>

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
};

void pumpEvents(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

HttpResponse sendRawHttp(quint16 port, const QByteArray& rawRequest)
{
    HttpResponse resp;
    QTcpSocket socket;
    QByteArray received;
    bool done = false;

    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);

    QObject::connect(&socket, &QTcpSocket::connected, &socket, [&socket, rawRequest]() {
        socket.write(rawRequest);
        socket.flush();
    });
    QObject::connect(&socket, &QTcpSocket::readyRead, &socket, [&socket, &received]() {
        received.append(socket.readAll());
    });
    QObject::connect(&socket, &QTcpSocket::disconnected, &loop, [&loop, &done]() {
        done = true;
        loop.quit();
    });
    QObject::connect(&timeout, &QTimer::timeout, &loop, [&loop, &socket]() {
        socket.abort();
        loop.quit();
    });

    timeout.start(3000);
    socket.connectToHost(QHostAddress::LocalHost, port);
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
};

SessionCreds authenticateV2(quint16 port, const QString& pin)
{
    SessionCreds creds;
    const HttpResponse ch = sendRawHttp(port, "GET /challenge HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
    if (ch.statusCode != 200) {
        return creds;
    }
    const QString challengeId = ch.json.value(QStringLiteral("challengeId")).toString();
    const QString nonce = ch.json.value(QStringLiteral("nonce")).toString();
    const QByteArray proof = LuarIdeUtils::computeChallengeProofHex(pin, challengeId, nonce);
    const QByteArray body = QJsonDocument(QJsonObject{
        { QStringLiteral("challengeId"), challengeId },
        { QStringLiteral("proof"), QString::fromLatin1(proof) }
    }).toJson(QJsonDocument::Compact);

    const HttpResponse auth = sendRawHttp(
        port,
        "POST /auth HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: " +
            QByteArray::number(body.size()) + "\r\n\r\n" + body);
    if (auth.statusCode == 200) {
        creds.ok = true;
        creds.sessionId = auth.json.value(QStringLiteral("sessionId")).toString();
        creds.sessionSecret = auth.json.value(QStringLiteral("sessionSecret")).toString().toLatin1();
    }
    return creds;
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("LuarPlayTest"));
    QCoreApplication::setApplicationName(QStringLiteral("IdeCompanionIntegrationTest"));
    Q_UNUSED(app);

    const QString kTestPin = QStringLiteral("482913");

    // Server 1: Full Protocol v2 auth, replay, expiration, revocation, malformed, concurrency, compatibility
    {
        IdeCompanion server;
        server.setPairingPinForTest(kTestPin);
        CHECK(server.startServerOnPort(0, QHostAddress::LocalHost));
        const quint16 port = server.serverPort();
        CHECK(port > 0);

        // 1. Legacy v1 denied by default with 426 Upgrade Required
        const HttpResponse v1Blocked = sendRawHttp(
            port, "GET /status HTTP/1.1\r\nHost: 127.0.0.1\r\nX-Luar-Ide-Pin: 482913\r\n\r\n");
        CHECK(v1Blocked.statusCode == 426);
        CHECK(v1Blocked.json.value(QStringLiteral("error")).toString() == QStringLiteral("protocol_upgrade_required"));

        // 2. Legacy v1 allowed when explicitly toggled on, returning upgradeRecommended: true
        server.setAllowLegacyPinAuth(true);
        const HttpResponse v1Allowed = sendRawHttp(
            port, "GET /status HTTP/1.1\r\nHost: 127.0.0.1\r\nX-Luar-Ide-Pin: 482913\r\n\r\n");
        CHECK(v1Allowed.statusCode == 200);
        CHECK(v1Allowed.json.value(QStringLiteral("protocol")).toInt() == 1);
        CHECK(v1Allowed.json.value(QStringLiteral("upgradeRecommended")).toBool());
        server.setAllowLegacyPinAuth(false);

        // 3. Challenge + single-use replay rejection
        const HttpResponse ch = sendRawHttp(port, "GET /challenge HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
        CHECK(ch.statusCode == 200);
        CHECK(ch.json.value(QStringLiteral("protocol")).toInt() == 2);
        const QString cid = ch.json.value(QStringLiteral("challengeId")).toString();
        const QString cnonce = ch.json.value(QStringLiteral("nonce")).toString();
        const QByteArray goodProof = LuarIdeUtils::computeChallengeProofHex(kTestPin, cid, cnonce);
        const QByteArray authBody = QJsonDocument(QJsonObject{
            { QStringLiteral("challengeId"), cid },
            { QStringLiteral("proof"), QString::fromLatin1(goodProof) }
        }).toJson(QJsonDocument::Compact);
        const QByteArray authReq = "POST /auth HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: " +
                                   QByteArray::number(authBody.size()) + "\r\n\r\n" + authBody;
        const HttpResponse authOk = sendRawHttp(port, authReq);
        CHECK(authOk.statusCode == 200);
        const QString sid = authOk.json.value(QStringLiteral("sessionId")).toString();
        const QByteArray ssec = authOk.json.value(QStringLiteral("sessionSecret")).toString().toLatin1();
        CHECK(server.activeSessionCount() == 1);

        // Replay same challengeId -> rejected
        const HttpResponse chReplay = sendRawHttp(port, authReq);
        CHECK(chReplay.statusCode == 403);

        // 4. Signed v2 GET /status + replay nonce detection + stale timestamp
        const qint64 nowSec = QDateTime::currentSecsSinceEpoch();
        const QByteArray n1 = "0102030405060708090a0b0c0d0e0f10";
        const HttpResponse statusOk = sendRawHttp(
            port, buildSignedRequest("GET", "/status", sid, ssec, nowSec, n1, QByteArray()));
        CHECK(statusOk.statusCode == 200);
        CHECK(statusOk.json.value(QStringLiteral("protocol")).toInt() == 2);

        const HttpResponse nonceReplay = sendRawHttp(
            port, buildSignedRequest("GET", "/status", sid, ssec, nowSec, n1, QByteArray()));
        CHECK(nonceReplay.statusCode == 401);
        CHECK(nonceReplay.json.value(QStringLiteral("error")).toString() == QStringLiteral("replay_detected"));

        const HttpResponse staleTs = sendRawHttp(
            port, buildSignedRequest("GET", "/status", sid, ssec, nowSec - 120,
                                     "1112131415161718191a1b1c1d1e1f20", QByteArray()));
        CHECK(staleTs.statusCode == 401);
        CHECK(staleTs.json.value(QStringLiteral("error")).toString() == QStringLiteral("timestamp_out_of_range"));

        // 5. Disallowed IDE, uninstalled IDE, invalid/closed window
        const QByteArray badIdeBody = "{\"id\":\"cmd.exe\"}";
        const HttpResponse badIde = sendRawHttp(
            port, buildSignedRequest("POST", "/launch", sid, ssec, nowSec,
                                     "2122232425262728292a2b2c2d2e2f30", badIdeBody));
        CHECK(badIde.statusCode == 400);

        const QByteArray missingIdeBody = "{\"id\":\"visualstudio\"}";
        const HttpResponse missingIde = sendRawHttp(
            port, buildSignedRequest("POST", "/launch", sid, ssec, nowSec,
                                     "3132333435363738393a3b3c3d3e3f40", missingIdeBody));
        CHECK(missingIde.statusCode == 404);
        CHECK(missingIde.json.value(QStringLiteral("error")).toString() == QStringLiteral("ide_not_installed"));

        const QByteArray badWinBody = "{\"hwnd\":\"999999\"}";
        const HttpResponse badWin = sendRawHttp(
            port, buildSignedRequest("POST", "/focus", sid, ssec, nowSec,
                                     "4142434445464748494a4b4c4d4e4f50", badWinBody));
        CHECK(badWin.statusCode == 404);
        CHECK(badWin.json.value(QStringLiteral("error")).toString() == QStringLiteral("window_closed"));

        // 6. Malformed, oversized (>4KB), unsupported method DELETE
        CHECK(sendRawHttp(port, "GARBAGE\r\n\r\n").statusCode == 400);
        CHECK(sendRawHttp(port, "GET /status HTTP/1.1\r\nX-Pad: " + QByteArray(4500, 'A') + "\r\n\r\n").statusCode == 413);
        CHECK(sendRawHttp(port, "DELETE /status HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n").statusCode == 405);

        // 7. Concurrent sockets + abrupt disconnect recovery
        QList<QTcpSocket*> sockets;
        for (int i = 0; i < 20; ++i) {
            QTcpSocket* s = new QTcpSocket();
            s->connectToHost(QHostAddress::LocalHost, port);
            sockets.append(s);
        }
        pumpEvents(120);
        for (QTcpSocket* s : sockets) {
            s->abort();
            delete s;
        }
        pumpEvents(60);

        const HttpResponse afterBurst = sendRawHttp(
            port, buildSignedRequest("GET", "/status", sid, ssec,
                                     QDateTime::currentSecsSinceEpoch(),
                                     "5152535455565758595a5b5c5d5e5f60", QByteArray()));
        CHECK(afterBurst.statusCode == 200);

        // 8. Session revocation
        server.revokeAllSessions();
        CHECK(server.activeSessionCount() == 0);
        const HttpResponse revoked = sendRawHttp(
            port, buildSignedRequest("GET", "/status", sid, ssec,
                                     QDateTime::currentSecsSinceEpoch(),
                                     "6162636465666768696a6b6c6d6e6f70", QByteArray()));
        CHECK(revoked.statusCode == 401);
        CHECK(revoked.json.value(QStringLiteral("error")).toString() == QStringLiteral("session_expired"));

        server.stopServer();
    }

    // Server 2: Session expiration test (TTL = 1s)
    {
        IdeCompanion expServer;
        expServer.setPairingPinForTest(kTestPin);
        expServer.setOverrideSessionTtlSeconds(1);
        CHECK(expServer.startServerOnPort(0, QHostAddress::LocalHost));
        const quint16 port = expServer.serverPort();

        const SessionCreds creds = authenticateV2(port, kTestPin);
        CHECK(creds.ok);
        pumpEvents(1250);

        const HttpResponse expired = sendRawHttp(
            port, buildSignedRequest("GET", "/status", creds.sessionId, creds.sessionSecret,
                                     QDateTime::currentSecsSinceEpoch(),
                                     "7172737475767778797a7b7c7d7e7f80", QByteArray()));
        CHECK(expired.statusCode == 401);
        CHECK(expired.json.value(QStringLiteral("error")).toString() == QStringLiteral("session_expired"));
        expServer.stopServer();
    }

    // Server 3: Wrong PIN & rate-limit lockout (5 failures -> 429)
    {
        IdeCompanion rateServer;
        rateServer.setPairingPinForTest(kTestPin);
        CHECK(rateServer.startServerOnPort(0, QHostAddress::LocalHost));
        const quint16 port = rateServer.serverPort();

        int lastStatus = 0;
        for (int attempt = 0; attempt < 5; ++attempt) {
            const HttpResponse ch = sendRawHttp(port, "GET /challenge HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
            CHECK(ch.statusCode == 200);
            const QString cid = ch.json.value(QStringLiteral("challengeId")).toString();
            const QString cnonce = ch.json.value(QStringLiteral("nonce")).toString();
            const QByteArray wrongProof = LuarIdeUtils::computeChallengeProofHex(
                QStringLiteral("000000"), cid, cnonce);
            const QByteArray body = QJsonDocument(QJsonObject{
                { QStringLiteral("challengeId"), cid },
                { QStringLiteral("proof"), QString::fromLatin1(wrongProof) }
            }).toJson(QJsonDocument::Compact);
            const HttpResponse resp = sendRawHttp(
                port,
                "POST /auth HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: " +
                    QByteArray::number(body.size()) + "\r\n\r\n" + body);
            lastStatus = resp.statusCode;
        }
        CHECK(lastStatus == 429);

        // Even valid challenge requests are blocked during lockout
        const HttpResponse locked = sendRawHttp(port, "GET /challenge HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
        CHECK(locked.statusCode == 429);
        CHECK(locked.json.value(QStringLiteral("error")).toString() == QStringLiteral("locked_out"));
        rateServer.stopServer();
    }

    if (g_failures > 0) {
        qCritical().noquote() << QStringLiteral("IDE Companion integration tests FAILED (%1 failure(s)).").arg(g_failures);
        return 1;
    }
    qInfo().noquote() << QStringLiteral("IDE Companion integration tests PASSED.");
    return 0;
}
