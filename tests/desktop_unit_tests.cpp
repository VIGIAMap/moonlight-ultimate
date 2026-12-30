#include <QCoreApplication>
#include <QDebug>
#include <QString>

#include "../app/backend/luarutils.h"
#include "../app/backend/luarideutils.h"
#include "../app/backend/luarversionutils.h"

namespace {
int g_failures = 0;

void check(bool condition, const char* expr, int line)
{
    if (!condition) {
        qCritical().noquote() << QStringLiteral("FAIL [line %1]: %2").arg(line).arg(QString::fromLatin1(expr));
        ++g_failures;
    }
}
} // namespace

#define CHECK(expr) check((expr), #expr, __LINE__)

static void testThemeNormalization()
{
    CHECK(LuarUtils::normalizeThemeId(QStringLiteral("crimson")) == QStringLiteral("crimson"));
    CHECK(LuarUtils::normalizeThemeId(QStringLiteral("LUAR")) == QStringLiteral("luar"));
    CHECK(LuarUtils::normalizeThemeId(QStringLiteral("  Obsidian ")) == QStringLiteral("obsidian"));
    CHECK(LuarUtils::normalizeThemeId(QStringLiteral("ember")) == QStringLiteral("ember"));
    CHECK(LuarUtils::normalizeThemeId(QStringLiteral("Paper")) == QStringLiteral("paper"));
    CHECK(LuarUtils::normalizeThemeId(QStringLiteral("unknown")) == QStringLiteral("crimson"));
    CHECK(LuarUtils::normalizeThemeId(QString()) == QStringLiteral("crimson"));
}

static void testOverlayCornerAndPins()
{
    CHECK(LuarUtils::normalizeOverlayCorner(QStringLiteral("top-right")) == QStringLiteral("top-right"));
    CHECK(LuarUtils::normalizeOverlayCorner(QStringLiteral("BOTTOM-LEFT")) == QStringLiteral("bottom-left"));
    CHECK(LuarUtils::normalizeOverlayCorner(QStringLiteral("bottom-right")) == QStringLiteral("bottom-right"));
    CHECK(LuarUtils::normalizeOverlayCorner(QStringLiteral("center")) == QStringLiteral("top-left"));

    CHECK(LuarUtils::isValidFourDigitPin(QStringLiteral("0042")));
    CHECK(LuarUtils::isValidFourDigitPin(QStringLiteral("9876")));
    CHECK(!LuarUtils::isValidFourDigitPin(QStringLiteral("123")));
    CHECK(!LuarUtils::isValidFourDigitPin(QStringLiteral("12345")));
    CHECK(!LuarUtils::isValidFourDigitPin(QStringLiteral("12a4")));

    CHECK(LuarUtils::constantTimeEquals(QByteArrayLiteral("abcdef"), QByteArrayLiteral("abcdef")));
    CHECK(!LuarUtils::constantTimeEquals(QByteArrayLiteral("abcdef"), QByteArrayLiteral("abcdeg")));
    CHECK(!LuarUtils::constantTimeEquals(QByteArrayLiteral("abc"), QByteArrayLiteral("abcd")));

    CHECK(LuarUtils::sanitizeDeviceName(QStringLiteral("  PC\nGaming\x7F  ")) == QStringLiteral("PCGaming"));
    CHECK(LuarUtils::sanitizeDeviceName(QStringLiteral("   ")) == QStringLiteral("Dispositivo Luar Play"));
    CHECK(LuarUtils::sanitizeDeviceName(QString(80, QLatin1Char('A'))).size() == 48);
}

static void testAddressValidation()
{
    CHECK(LuarUtils::stripIpv6Brackets(QStringLiteral("[fe80::1]")) == QStringLiteral("fe80::1"));
    CHECK(LuarUtils::stripIpv6Brackets(QStringLiteral("192.168.1.5")) == QStringLiteral("192.168.1.5"));

    CHECK(LuarUtils::isValidIpLiteral(QStringLiteral("192.168.1.25")));
    CHECK(LuarUtils::isValidIpLiteral(QStringLiteral("100.64.0.10")));
    CHECK(LuarUtils::isValidIpLiteral(QStringLiteral("fe80::1")));
    CHECK(LuarUtils::isValidIpLiteral(QStringLiteral("[2001:db8::1]")));
    CHECK(!LuarUtils::isValidIpLiteral(QStringLiteral("999.999.999.999")));
    CHECK(!LuarUtils::isValidIpLiteral(QStringLiteral("home.duckdns.org")));

    CHECK(LuarUtils::isValidHostname(QStringLiteral("home.duckdns.org")));
    CHECK(LuarUtils::isValidHostname(QStringLiteral("pc-01.example.co.pt")));
    CHECK(!LuarUtils::isValidHostname(QStringLiteral("localhost")));
    CHECK(!LuarUtils::isValidHostname(QStringLiteral("1.2.3")));
    CHECK(!LuarUtils::isValidHostname(QStringLiteral("foo.com;rm")));
    CHECK(!LuarUtils::isValidHostname(QStringLiteral("bad host.com")));

    CHECK(LuarUtils::isValidExternalEndpoint(QStringLiteral("203.0.113.7")));
    CHECK(LuarUtils::isValidExternalEndpoint(QStringLiteral("meupc.duckdns.org")));
    CHECK(!LuarUtils::isValidExternalEndpoint(QStringLiteral("not valid")));
}

static void testInviteParsing()
{
    const QString fullUrl = QStringLiteral(
        "luar://pair?lan=192.168.1.10&ts=100.80.20.30&vpn=10.147.17.5&wan=meupc.duckdns.org"
        "&port=47995&token=0123456789ABCDEF0123456789abcdef&name=PC%20Sala");
    const LuarUtils::ParsedInvite full = LuarUtils::parseInviteUrl(fullUrl);
    CHECK(full.valid);
    CHECK(full.lanIp == QStringLiteral("192.168.1.10"));
    CHECK(full.tailscaleIp == QStringLiteral("100.80.20.30"));
    CHECK(full.vpnIp == QStringLiteral("10.147.17.5"));
    CHECK(full.wanHost == QStringLiteral("meupc.duckdns.org"));
    CHECK(full.port == 47995);
    CHECK(full.token == QStringLiteral("0123456789abcdef0123456789abcdef"));
    CHECK(full.name == QStringLiteral("PC Sala"));

    const LuarUtils::ParsedInvite ddnsOnly = LuarUtils::parseInviteUrl(
        QStringLiteral("luar://pair?wan=meupc.duckdns.org&port=47995&token=abcdef0123456789"));
    CHECK(ddnsOnly.valid);
    CHECK(ddnsOnly.wanHost == QStringLiteral("meupc.duckdns.org"));
    CHECK(ddnsOnly.lanIp.isEmpty());

    const LuarUtils::ParsedInvite ipv6 = LuarUtils::parseInviteUrl(
        QStringLiteral("luar://pair?lan=[fe80::1]&port=47995&token=abcdef0123456789"));
    CHECK(ipv6.valid);
    CHECK(ipv6.lanIp == QStringLiteral("fe80::1"));

    CHECK(!LuarUtils::parseInviteUrl(QStringLiteral("http://pair?lan=192.168.1.10&port=47995&token=abcdef0123456789")).valid);
    CHECK(!LuarUtils::parseInviteUrl(QStringLiteral("luar://pair?lan=192.168.1.10&port=47995&token=short")).valid);
    CHECK(!LuarUtils::parseInviteUrl(QStringLiteral("luar://pair?lan=192.168.1.10&port=47995&token=zzzzzzzzzzzzzzzz")).valid);
    CHECK(!LuarUtils::parseInviteUrl(QStringLiteral("luar://pair?lan=192.168.1.10&port=0&token=abcdef0123456789")).valid);
    CHECK(!LuarUtils::parseInviteUrl(QStringLiteral("luar://pair?lan=192.168.1.10&port=70000&token=abcdef0123456789")).valid);
    CHECK(!LuarUtils::parseInviteUrl(QStringLiteral("luar://pair?port=47995&token=abcdef0123456789")).valid);
    CHECK(!LuarUtils::parseInviteUrl(QStringLiteral("luar://pair?wan=foo.com;rm&port=47995&token=abcdef0123456789")).valid);
}

static void testVersionUtils()
{
    CHECK(LuarVersionUtils::parseVersionNumber(QStringLiteral("v6.2.0-ultimate.18")) == QVersionNumber(6, 2, 0));
    CHECK(LuarVersionUtils::parseVersionNumber(QStringLiteral("6.2.0")) == QVersionNumber(6, 2, 0));
    CHECK(LuarVersionUtils::parseVersionNumber(QStringLiteral("6.2.18.0")) == QVersionNumber({6, 2, 18, 0}));

    CHECK(LuarVersionUtils::extractBuildSuffix(QStringLiteral("v6.2.0-ultimate.18")) == 18);
    CHECK(LuarVersionUtils::extractBuildSuffix(QStringLiteral("v6.2.0-luar.3")) == 3);
    CHECK(LuarVersionUtils::extractBuildSuffix(QStringLiteral("v6.2.0")) == 0);

    CHECK(LuarVersionUtils::isNewerRelease(QVersionNumber(6, 2, 0), 17, QVersionNumber(6, 2, 0), 18));
    CHECK(!LuarVersionUtils::isNewerRelease(QVersionNumber(6, 2, 0), 18, QVersionNumber(6, 2, 0), 18));
    CHECK(!LuarVersionUtils::isNewerRelease(QVersionNumber(6, 2, 0), 18, QVersionNumber(6, 2, 0), 16));
    CHECK(LuarVersionUtils::isNewerRelease(QVersionNumber(6, 2, 0), 99, QVersionNumber(6, 3, 0), 0));

    CHECK(LuarVersionUtils::isDesktopReleaseTag(QStringLiteral("v6.2.0-ultimate.18")));
    CHECK(!LuarVersionUtils::isDesktopReleaseTag(QStringLiteral("android-12.2-ultimate.27")));
    CHECK(!LuarVersionUtils::isDesktopReleaseTag(QStringLiteral("ANDROID-12.2-ultimate.28")));
    CHECK(!LuarVersionUtils::isDesktopReleaseTag(QString()));

    CHECK(LuarVersionUtils::isKnownDesktopWindowsAsset(QStringLiteral("LuarPlay-win-x64.zip")));
    CHECK(LuarVersionUtils::isKnownDesktopWindowsAsset(QStringLiteral("LuarPlay-win-arm64.zip")));
    CHECK(LuarVersionUtils::isKnownDesktopWindowsAsset(QStringLiteral("MoonlightUltimate-win-x64.zip")));
    CHECK(!LuarVersionUtils::isKnownDesktopWindowsAsset(QStringLiteral("Luar-Play.apk")));

    const QString validSha(64, QLatin1Char('a'));
    const QString shortSha(63, QLatin1Char('a'));
    const QString badSha = QString(63, QLatin1Char('a')) + QLatin1Char('z');
    CHECK(LuarVersionUtils::isValidSha256Hex(validSha));
    CHECK(!LuarVersionUtils::isValidSha256Hex(shortSha));
    CHECK(!LuarVersionUtils::isValidSha256Hex(badSha));
}

static void testIdeUtils()
{
    CHECK(LuarIdeUtils::isValidIdePin(QStringLiteral("012345")));
    CHECK(LuarIdeUtils::isValidIdePin(QStringLiteral("999999")));
    CHECK(!LuarIdeUtils::isValidIdePin(QStringLiteral("12345")));
    CHECK(!LuarIdeUtils::isValidIdePin(QStringLiteral("1234567")));
    CHECK(!LuarIdeUtils::isValidIdePin(QStringLiteral("12ab56")));

    CHECK(LuarIdeUtils::isKnownIdeId(QStringLiteral("antigravity")));
    CHECK(LuarIdeUtils::isKnownIdeId(QStringLiteral("VSCode")));
    CHECK(LuarIdeUtils::isKnownIdeId(QStringLiteral("cursor")));
    CHECK(!LuarIdeUtils::isKnownIdeId(QStringLiteral("powershell")));
    CHECK(!LuarIdeUtils::isKnownIdeId(QStringLiteral("cmd.exe")));

    CHECK(LuarIdeUtils::classifyWindowCategory(QStringLiteral("Antigravity.exe"), QStringLiteral("Chat")) == QStringLiteral("ide"));
    CHECK(LuarIdeUtils::classifyWindowCategory(QStringLiteral("Code.exe"), QStringLiteral("main.cpp")) == QStringLiteral("ide"));
    CHECK(LuarIdeUtils::classifyWindowCategory(QStringLiteral("WindowsTerminal.exe"), QStringLiteral("pwsh")) == QStringLiteral("terminal"));
    CHECK(LuarIdeUtils::classifyWindowCategory(QStringLiteral("chrome.exe"), QStringLiteral("GitHub")) == QStringLiteral("browser"));
    CHECK(LuarIdeUtils::classifyWindowCategory(QStringLiteral("notepad.exe"), QStringLiteral("notes.txt")) == QStringLiteral("app"));

    CHECK(LuarIdeUtils::sanitizeWindowTitle(QStringLiteral("  Hello\nWorld\x7F  ")) == QStringLiteral("HelloWorld"));
    CHECK(LuarIdeUtils::sanitizeWindowTitle(QString(150, QLatin1Char('X'))).size() == 96);

    QByteArray method, path, pin, body;
    CHECK(LuarIdeUtils::parseHttpRequestLine(
        QByteArrayLiteral("GET /status HTTP/1.1\r\nHost: 127.0.0.1\r\nx-luar-ide-pin: 654321\r\n\r\n"),
        method, path, pin, body));
    CHECK(method == "GET");
    CHECK(path == "/status");
    CHECK(pin == "654321");
    CHECK(body.isEmpty());

    CHECK(LuarIdeUtils::parseHttpRequestLine(
        QByteArrayLiteral("POST /focus HTTP/1.1\r\nX-Luar-Ide-Pin: 112233\r\nContent-Length: 14\r\n\r\n{\"hwnd\":\"123\"}"),
        method, path, pin, body));
    CHECK(method == "POST");
    CHECK(path == "/focus");
    CHECK(pin == "112233");
    CHECK(body == "{\"hwnd\":\"123\"}");

    CHECK(!LuarIdeUtils::parseHttpRequestLine(QByteArrayLiteral("GET /status HTTP/1.1"), method, path, pin, body));
    CHECK(!LuarIdeUtils::parseHttpRequestLine(QByteArray(5000, 'A'), method, path, pin, body));
}

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    Q_UNUSED(app);

    testThemeNormalization();
    testOverlayCornerAndPins();
    testAddressValidation();
    testInviteParsing();
    testVersionUtils();
    testIdeUtils();

    if (g_failures > 0) {
        qCritical().noquote() << QStringLiteral("Desktop unit tests FAILED (%1 failure(s)).").arg(g_failures);
        return 1;
    }
    qInfo().noquote() << QStringLiteral("Desktop unit tests PASSED.");
    return 0;
}
