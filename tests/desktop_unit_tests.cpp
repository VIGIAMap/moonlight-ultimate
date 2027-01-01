#include <QCoreApplication>
#include <QDebug>
#include <QHostAddress>
#include <QString>
#include <QUrl>

#include <chrono>
#include <limits>
#include <thread>

#include "../app/backend/luarutils.h"
#include "../app/backend/luarideutils.h"
#include "../app/backend/luarstreamadvisor.h"
#include "../app/backend/luarversionutils.h"
#include "../app/streaming/bandwidth.h"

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
    CHECK(LuarUtils::normalizeThemeId(QStringLiteral("sunset")) == QStringLiteral("sunset"));
    CHECK(LuarUtils::normalizeThemeId(QStringLiteral("SUNSET")) == QStringLiteral("sunset"));
    CHECK(LuarUtils::normalizeThemeId(QStringLiteral("crimson")) == QStringLiteral("crimson"));
    CHECK(LuarUtils::normalizeThemeId(QStringLiteral("LUAR")) == QStringLiteral("luar"));
    CHECK(LuarUtils::normalizeThemeId(QStringLiteral("  Obsidian ")) == QStringLiteral("obsidian"));
    CHECK(LuarUtils::normalizeThemeId(QStringLiteral("ember")) == QStringLiteral("ember"));
    CHECK(LuarUtils::normalizeThemeId(QStringLiteral("Paper")) == QStringLiteral("paper"));
    CHECK(LuarUtils::normalizeThemeId(QStringLiteral("unknown")) == QStringLiteral("sunset"));
    CHECK(LuarUtils::normalizeThemeId(QString()) == QStringLiteral("sunset"));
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

    // All 14 supported IDE adapters must be allowlisted and correctly identified
    CHECK(LuarIdeUtils::allIdeAdapters().size() == 14);
    const QStringList knownIds = {
        QStringLiteral("antigravity"), QStringLiteral("vscode"), QStringLiteral("vscode-insiders"),
        QStringLiteral("cursor"), QStringLiteral("windsurf"), QStringLiteral("visualstudio"),
        QStringLiteral("androidstudio"), QStringLiteral("idea"), QStringLiteral("pycharm"),
        QStringLiteral("webstorm"), QStringLiteral("clion"), QStringLiteral("rider"),
        QStringLiteral("goland"), QStringLiteral("phpstorm")
    };
    for (const QString& id : knownIds) {
        CHECK(LuarIdeUtils::isKnownIdeId(id));
    }
    CHECK(!LuarIdeUtils::isKnownIdeId(QStringLiteral("powershell")));
    CHECK(!LuarIdeUtils::isKnownIdeId(QStringLiteral("cmd.exe")));
    CHECK(!LuarIdeUtils::isKnownIdeId(QStringLiteral("regedit")));

    CHECK(LuarIdeUtils::identifyIdeId(QStringLiteral("Antigravity.exe"), QStringLiteral("Chat")) == QStringLiteral("antigravity"));
    CHECK(LuarIdeUtils::identifyIdeId(QStringLiteral("Code.exe"), QStringLiteral("main.cpp - Visual Studio Code")) == QStringLiteral("vscode"));
    CHECK(LuarIdeUtils::identifyIdeId(QStringLiteral("Code - Insiders.exe"), QStringLiteral("Visual Studio Code - Insiders")) == QStringLiteral("vscode-insiders"));
    CHECK(LuarIdeUtils::identifyIdeId(QStringLiteral("devenv.exe"), QStringLiteral("Solution - Microsoft Visual Studio")) == QStringLiteral("visualstudio"));
    CHECK(LuarIdeUtils::identifyIdeId(QStringLiteral("studio64.exe"), QStringLiteral("Android Studio")) == QStringLiteral("androidstudio"));
    CHECK(LuarIdeUtils::identifyIdeId(QStringLiteral("clion64.exe"), QStringLiteral("CLion")) == QStringLiteral("clion"));
    CHECK(LuarIdeUtils::identifyIdeId(QStringLiteral("goland64.exe"), QStringLiteral("GoLand")) == QStringLiteral("goland"));
    CHECK(LuarIdeUtils::identifyIdeId(QStringLiteral("phpstorm64.exe"), QStringLiteral("PhpStorm")) == QStringLiteral("phpstorm"));
    CHECK(LuarIdeUtils::identifyIdeId(QStringLiteral("notepad.exe"), QStringLiteral("notes.txt")).isEmpty());

    // Disambiguation: title containing "Visual Studio Code" must map to vscode, never visualstudio
    CHECK(LuarIdeUtils::identifyIdeId(QString(), QStringLiteral("app.cpp - Visual Studio Code")) == QStringLiteral("vscode"));
    CHECK(LuarIdeUtils::identifyIdeId(QString(), QStringLiteral("app.cpp - Visual Studio Code - Insiders")) == QStringLiteral("vscode-insiders"));

    CHECK(LuarIdeUtils::classifyWindowCategory(QStringLiteral("Antigravity.exe"), QStringLiteral("Chat")) == QStringLiteral("ide"));
    CHECK(LuarIdeUtils::classifyWindowCategory(QStringLiteral("Code.exe"), QStringLiteral("main.cpp")) == QStringLiteral("ide"));
    CHECK(LuarIdeUtils::classifyWindowCategory(QStringLiteral("studio64.exe"), QStringLiteral("app")) == QStringLiteral("ide"));
    CHECK(LuarIdeUtils::classifyWindowCategory(QStringLiteral("WindowsTerminal.exe"), QStringLiteral("pwsh")) == QStringLiteral("terminal"));
    CHECK(LuarIdeUtils::classifyWindowCategory(QStringLiteral("chrome.exe"), QStringLiteral("GitHub")) == QStringLiteral("browser"));
    CHECK(LuarIdeUtils::classifyWindowCategory(QStringLiteral("notepad.exe"), QStringLiteral("notes.txt")) == QStringLiteral("app"));

    CHECK(LuarIdeUtils::sanitizeWindowTitle(QStringLiteral("  Hello\nWorld\x7F  ")) == QStringLiteral("HelloWorld"));
    CHECK(LuarIdeUtils::sanitizeWindowTitle(QString(150, QLatin1Char('X'))).size() == 96);

    // Network origin classification & allowlist: loopback, LAN, Tailscale/CGNAT, IPv6 link-local/ULA only
    CHECK(LuarIdeUtils::classifyClientAddress(QHostAddress(QStringLiteral("127.0.0.1"))) == QStringLiteral("loopback"));
    CHECK(LuarIdeUtils::classifyClientAddress(QHostAddress(QStringLiteral("::1"))) == QStringLiteral("loopback"));
    CHECK(LuarIdeUtils::classifyClientAddress(QHostAddress(QStringLiteral("192.168.1.42"))) == QStringLiteral("lan_ipv4"));
    CHECK(LuarIdeUtils::classifyClientAddress(QHostAddress(QStringLiteral("10.0.0.15"))) == QStringLiteral("lan_ipv4"));
    CHECK(LuarIdeUtils::classifyClientAddress(QHostAddress(QStringLiteral("172.16.5.9"))) == QStringLiteral("lan_ipv4"));
    CHECK(LuarIdeUtils::classifyClientAddress(QHostAddress(QStringLiteral("100.80.12.34"))) == QStringLiteral("tailscale_ipv4"));
    CHECK(LuarIdeUtils::classifyClientAddress(QHostAddress(QStringLiteral("::ffff:192.168.1.10"))) == QStringLiteral("lan_ipv4"));
    CHECK(LuarIdeUtils::classifyClientAddress(QHostAddress(QStringLiteral("::ffff:8.8.8.8"))) == QStringLiteral("blocked"));
    CHECK(LuarIdeUtils::classifyClientAddress(QHostAddress(QStringLiteral("fe80::1"))) == QStringLiteral("ipv6_link_local"));
    CHECK(LuarIdeUtils::classifyClientAddress(QHostAddress(QStringLiteral("fd7a:115c:a1e0::1"))) == QStringLiteral("ipv6_ula"));
    CHECK(LuarIdeUtils::classifyClientAddress(QHostAddress(QStringLiteral("0.0.0.0"))) == QStringLiteral("blocked"));
    CHECK(LuarIdeUtils::classifyClientAddress(QHostAddress(QStringLiteral("::"))) == QStringLiteral("blocked"));
    CHECK(LuarIdeUtils::classifyClientAddress(QHostAddress(QStringLiteral("169.254.1.1"))) == QStringLiteral("blocked"));
    CHECK(LuarIdeUtils::classifyClientAddress(QHostAddress(QStringLiteral("224.0.0.1"))) == QStringLiteral("blocked"));
    CHECK(LuarIdeUtils::classifyClientAddress(QHostAddress(QStringLiteral("ff02::1"))) == QStringLiteral("blocked"));
    CHECK(LuarIdeUtils::classifyClientAddress(QHostAddress(QStringLiteral("203.0.113.5"))) == QStringLiteral("blocked"));

    CHECK(LuarIdeUtils::isAllowedClientAddress(QHostAddress(QStringLiteral("127.0.0.1"))));
    CHECK(LuarIdeUtils::isAllowedClientAddress(QHostAddress(QStringLiteral("127.0.0.1")), true));
    CHECK(!LuarIdeUtils::isAllowedClientAddress(QHostAddress(QStringLiteral("192.168.1.42")), true));
    CHECK(LuarIdeUtils::isAllowedClientAddress(QHostAddress(QStringLiteral("192.168.1.42"))));
    CHECK(LuarIdeUtils::isAllowedClientAddress(QHostAddress(QStringLiteral("10.0.0.15"))));
    CHECK(LuarIdeUtils::isAllowedClientAddress(QHostAddress(QStringLiteral("172.16.5.9"))));
    CHECK(LuarIdeUtils::isAllowedClientAddress(QHostAddress(QStringLiteral("100.80.12.34"))));
    CHECK(LuarIdeUtils::isAllowedClientAddress(QHostAddress(QStringLiteral("::ffff:192.168.1.10"))));
    CHECK(LuarIdeUtils::isAllowedClientAddress(QHostAddress(QStringLiteral("::1"))));
    CHECK(LuarIdeUtils::isAllowedClientAddress(QHostAddress(QStringLiteral("fe80::1"))));
    CHECK(LuarIdeUtils::isAllowedClientAddress(QHostAddress(QStringLiteral("fd7a:115c:a1e0::1"))));
    CHECK(!LuarIdeUtils::isAllowedClientAddress(QHostAddress(QStringLiteral("8.8.8.8"))));
    CHECK(!LuarIdeUtils::isAllowedClientAddress(QHostAddress(QStringLiteral("1.1.1.1"))));
    CHECK(!LuarIdeUtils::isAllowedClientAddress(QHostAddress(QStringLiteral("203.0.113.5"))));
    CHECK(!LuarIdeUtils::isAllowedClientAddress(QHostAddress(QStringLiteral("2001:4860:4860::8888"))));
    CHECK(!LuarIdeUtils::isAllowedClientAddress(QHostAddress()));

    // Project path validation & fingerprint formatting
    CHECK(LuarIdeUtils::isSafeProjectPath(QStringLiteral("C:/Users/dev/project")));
    CHECK(!LuarIdeUtils::isSafeProjectPath(QString()));
    CHECK(!LuarIdeUtils::isSafeProjectPath(QStringLiteral("--exec=calc")));
    CHECK(!LuarIdeUtils::isSafeProjectPath(QStringLiteral("C:/bad\npath")));
    CHECK(!LuarIdeUtils::isSafeProjectPath(QString(600, QLatin1Char('a'))));
    CHECK(LuarIdeUtils::formatFingerprintShort(QStringLiteral("0123456789abcdef0123456789abcdef")) ==
          QStringLiteral("01:23:45:67:89:AB:CD:EF"));
    CHECK(LuarIdeUtils::isValidSha256Hex(QByteArrayLiteral("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef")));
    CHECK(!LuarIdeUtils::isValidSha256Hex(QByteArrayLiteral("0123456789abcdef")));

    // Cross-platform PBKDF2-HMAC-SHA256 (100k) + TLS channel-bound golden vectors
    const QString kFp = QStringLiteral("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef");
    CHECK(LuarIdeUtils::derivePinKeyPbkdf2(
              QStringLiteral("482913"),
              QByteArrayLiteral("00112233445566778899aabbccddeeff"),
              100000).toHex() ==
          QByteArrayLiteral("1faabb3c8ee8f38345433317fef44e6904bf158bed9bad52c62dadfd4e55eb1e"));
    CHECK(LuarIdeUtils::computeChallengeProofV2Hex(
              QStringLiteral("482913"),
              QByteArrayLiteral("00112233445566778899aabbccddeeff"),
              100000,
              QStringLiteral("ch-test-01"),
              QStringLiteral("ffeeddccbbaa99887766554433221100"),
              kFp) ==
          QByteArrayLiteral("36d57c81126d91b8e0e07172146ad312b0a630364e1b1764f3e5f699ed48d162"));
    // Changing fingerprint must change PBKDF2 channel-bound proof
    CHECK(LuarIdeUtils::computeChallengeProofV2Hex(
              QStringLiteral("482913"),
              QByteArrayLiteral("00112233445566778899aabbccddeeff"),
              1000,
              QStringLiteral("ch-test-01"),
              QStringLiteral("ffeeddccbbaa99887766554433221100"),
              QString(64, QLatin1Char('a'))) !=
          LuarIdeUtils::computeChallengeProofV2Hex(
              QStringLiteral("482913"),
              QByteArrayLiteral("00112233445566778899aabbccddeeff"),
              1000,
              QStringLiteral("ch-test-01"),
              QStringLiteral("ffeeddccbbaa99887766554433221100"),
              QString(64, QLatin1Char('b'))));

    // Cross-platform HMAC-SHA256 golden test vectors (must match Android LuarIdeProtocolTest.java!)
    CHECK(LuarIdeUtils::computeChallengeProofHex(
              QStringLiteral("482913"),
              QStringLiteral("ch-test-01"),
              QStringLiteral("00112233445566778899aabbccddeeff")) ==
          QByteArrayLiteral("edd4ef99a0facd1971d742f7324c891b4b80dd7f883c2e1cccf8f18721aeb2a3"));
    CHECK(LuarIdeUtils::sha256Hex(QByteArrayLiteral("{\"hwnd\":\"42\"}")) ==
          QByteArrayLiteral("9704dfbeef7eeeea67d3e410311d8aa0082429c44b523868fa8ed0a9113ff535"));
    CHECK(LuarIdeUtils::computeRequestSignatureHex(
              QByteArrayLiteral("aabbccddeeff00112233445566778899aabbccddeeff00112233445566778899"),
              QByteArrayLiteral("POST"),
              QByteArrayLiteral("/focus"),
              QByteArrayLiteral("1700000000"),
              QByteArrayLiteral("fedcba9876543210fedcba9876543210"),
              QByteArrayLiteral("{\"hwnd\":\"42\"}")) ==
          QByteArrayLiteral("8b2dbd56cc7e56ed2d3d82196299ef1d8f73dc80fb738f73052d99bb8f260297"));

    CHECK(LuarIdeUtils::isTimestampWithinWindow(1000, 1060));
    CHECK(!LuarIdeUtils::isTimestampWithinWindow(1000, 1061));
    CHECK(LuarIdeUtils::isValidHexToken(QByteArrayLiteral("0123456789abcdef"), 16, 64));
    CHECK(!LuarIdeUtils::isValidHexToken(QByteArrayLiteral("0123456789abcdez"), 16, 64));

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

    // Strict rejection: missing headers, oversized, duplicate security header, path traversal, bad content-length
    LuarIdeUtils::ParsedHttpRequest strictReq;
    CHECK(!LuarIdeUtils::parseHttpRequestLine(QByteArrayLiteral("GET /status HTTP/1.1"), method, path, pin, body));
    CHECK(!LuarIdeUtils::parseHttpRequestLine(QByteArray(5000, 'A'), method, path, pin, body));
    CHECK(!LuarIdeUtils::parseHttpRequest(
        QByteArrayLiteral("GET /status HTTP/1.1\r\nX-Luar-Ide-Pin: 111111\r\nX-Luar-Ide-Pin: 222222\r\n\r\n"), strictReq));
    CHECK(!LuarIdeUtils::parseHttpRequest(
        QByteArrayLiteral("GET /../etc/passwd HTTP/1.1\r\nHost: localhost\r\n\r\n"), strictReq));
    CHECK(!LuarIdeUtils::parseHttpRequest(
        QByteArrayLiteral("POST /focus HTTP/1.1\r\nContent-Length: 99\r\n\r\n{}"), strictReq));
    CHECK(!LuarIdeUtils::parseHttpRequest(
        QByteArrayLiteral("POST /focus HTTP/1.1\r\nContent-Length: -5\r\n\r\n"), strictReq));
    // Reject browser CSRF (Origin) and proxy IP spoofing (X-Forwarded-For / Forwarded) headers
    CHECK(!LuarIdeUtils::parseHttpRequest(
        QByteArrayLiteral("GET /status HTTP/1.1\r\nOrigin: https://evil.example\r\n\r\n"), strictReq));
    CHECK(!LuarIdeUtils::parseHttpRequest(
        QByteArrayLiteral("GET /status HTTP/1.1\r\nX-Forwarded-For: 127.0.0.1\r\n\r\n"), strictReq));
    CHECK(!LuarIdeUtils::parseHttpRequest(
        QByteArrayLiteral("GET /status HTTP/1.1\r\nForwarded: for=127.0.0.1\r\n\r\n"), strictReq));
}

static void testLaunchUriAndInvitePeerSecurity()
{
    CHECK(LuarUtils::isSafeLaunchUri(QStringLiteral("steam://rungameid/12345")));
    CHECK(LuarUtils::isSafeLaunchUri(QStringLiteral("com.epicgames.launcher://apps/fn?action=launch")));
    CHECK(!LuarUtils::isSafeLaunchUri(QString()));
    CHECK(!LuarUtils::isSafeLaunchUri(QStringLiteral("steam://rungameid/1&calc")));
    CHECK(!LuarUtils::isSafeLaunchUri(QStringLiteral("steam://rungameid/$(id)")));
    CHECK(!LuarUtils::isSafeLaunchUri(QStringLiteral("steam://rungameid/`id`")));
    CHECK(!LuarUtils::isSafeLaunchUri(QStringLiteral("steam://rungameid/1;reboot")));
    CHECK(!LuarUtils::isSafeLaunchUri(QStringLiteral("steam://rungameid/1|sh")));
    CHECK(!LuarUtils::isSafeLaunchUri(QStringLiteral("steam://rungameid/1\\test")));
    CHECK(!LuarUtils::isSafeLaunchUri(QStringLiteral("steam://rungameid/1'test")));

    // External disabled -> allow loopback, RFC1918 LAN, Tailscale/CGNAT, IPv6 link-local & ULA only.
    CHECK(LuarUtils::isAllowedInvitePeerAddress(QHostAddress(QStringLiteral("127.0.0.1")), false));
    CHECK(LuarUtils::isAllowedInvitePeerAddress(QHostAddress(QStringLiteral("192.168.1.44")), false));
    CHECK(LuarUtils::isAllowedInvitePeerAddress(QHostAddress(QStringLiteral("10.0.0.5")), false));
    CHECK(LuarUtils::isAllowedInvitePeerAddress(QHostAddress(QStringLiteral("172.16.5.2")), false));
    CHECK(LuarUtils::isAllowedInvitePeerAddress(QHostAddress(QStringLiteral("100.80.12.34")), false));
    CHECK(LuarUtils::isAllowedInvitePeerAddress(QHostAddress(QStringLiteral("::1")), false));
    CHECK(LuarUtils::isAllowedInvitePeerAddress(QHostAddress(QStringLiteral("fe80::1")), false));
    CHECK(LuarUtils::isAllowedInvitePeerAddress(QHostAddress(QStringLiteral("fd7a:115c:a1e0::1")), false));
    CHECK(!LuarUtils::isAllowedInvitePeerAddress(QHostAddress(QStringLiteral("8.8.8.8")), false));
    CHECK(!LuarUtils::isAllowedInvitePeerAddress(QHostAddress(QStringLiteral("169.254.1.2")), false));
    CHECK(!LuarUtils::isAllowedInvitePeerAddress(QHostAddress(QStringLiteral("0.0.0.0")), false));
    CHECK(!LuarUtils::isAllowedInvitePeerAddress(QHostAddress(QStringLiteral("203.0.113.7")), false));
    CHECK(LuarUtils::isAllowedInvitePeerAddress(QHostAddress(QStringLiteral("8.8.8.8")), true));
    CHECK(!LuarUtils::isAllowedInvitePeerAddress(QHostAddress(), true));
}

static void testGitHubUpdateUrlAllowlist()
{
    CHECK(LuarVersionUtils::isAllowedGitHubUpdateUrl(QUrl(QStringLiteral("https://github.com/VIGIAMap/moonlight-ultimate/releases/tag/v6.2.0-ultimate.23"))));
    CHECK(LuarVersionUtils::isAllowedGitHubUpdateUrl(QUrl(QStringLiteral("https://objects.githubusercontent.com/pkg.zip"))));
    CHECK(LuarVersionUtils::isAllowedGitHubUpdateUrl(QUrl(QStringLiteral("https://release-assets.githubusercontent.com/pkg.zip"))));
    CHECK(!LuarVersionUtils::isAllowedGitHubUpdateUrl(QUrl(QStringLiteral("http://github.com/VIGIAMap/moonlight-ultimate"))));
    CHECK(!LuarVersionUtils::isAllowedGitHubUpdateUrl(QUrl(QStringLiteral("https://github.com.evil.example/pkg.zip"))));
    CHECK(!LuarVersionUtils::isAllowedGitHubUpdateUrl(QUrl(QStringLiteral("https://evil.example/pkg.zip"))));
}

static void testBandwidthTrackerReal()
{
    BandwidthTracker zeroGuard(0, 0);
    CHECK(zeroGuard.GetWindowSeconds() == 0U);
    zeroGuard.AddBytes(1024);

    BandwidthTracker tracker(1, 50);
    CHECK(tracker.GetWindowSeconds() == 1U);
    tracker.AddBytes(125000); // 1 Mbit inside a 50ms bucket => ~20 Mbps once completed
    std::this_thread::sleep_for(std::chrono::milliseconds(120));
    const double peak = tracker.GetPeakMbps();
    const double avg = tracker.GetAverageMbps();
    CHECK(peak > 10.0);
    CHECK(avg >= 0.0);

    // Saturation safety: must not wrap around on huge byte counts.
    BandwidthTracker sat(1, 50);
    sat.AddBytes(std::numeric_limits<size_t>::max() - 10);
    sat.AddBytes(100);
}

static void testStreamAdvisorAndBenchmarks()
{
    using namespace LuarStreamAdvisor;

    HardwareCapabilities lowCaps;
    lowCaps.totalRamGb = 4.0;
    lowCaps.cpuThreads = 4;
    lowCaps.hasHardwareDecode = false;
    CHECK(recommendHardwareProfile(lowCaps) == HardwareProfile::LowPower);

    HardwareCapabilities highCaps;
    highCaps.totalRamGb = 32.0;
    highCaps.cpuThreads = 16;
    highCaps.hasHardwareDecode = true;
    highCaps.hasDiscreteGpu = true;
    CHECK(recommendHardwareProfile(highCaps) == HardwareProfile::HighPerformance);

    CodecCapabilities cc;
    cc.hostSupportsAv1 = true;
    cc.hostSupportsHevc = true;
    cc.hostSupportsH264 = true;
    cc.clientSupportsAv1Hw = true;
    cc.clientSupportsHevcHw = true;
    cc.clientSupportsH264Hw = true;
    CHECK(selectBestCodec(cc) == VideoCodecFamily::Av1);
    CHECK(selectNextFallbackCodec(VideoCodecFamily::Av1, cc) == VideoCodecFamily::Hevc);
    CHECK(selectNextFallbackCodec(VideoCodecFamily::Hevc, cc) == VideoCodecFamily::H264);
    CHECK(selectNextFallbackCodec(VideoCodecFamily::H264, cc) == VideoCodecFamily::None);

    // Moonlight/Sunshine protocol does not support mid-stream bitrate changes.
    CHECK(!kProtocolSupportsInBandBitrateChange);

    // Link quality classification with real metrics and strict unavailable sentinels.
    StreamMetricsSample unknownSample;
    unknownSample.packetLossPercent = -1.0;
    unknownSample.estimatedRttMs = -1.0;
    unknownSample.estimatedRttVarianceMs = -1.0;
    unknownSample.averageDecodeTimeMs = -1.0;
    CHECK(classifyLinkQuality(unknownSample, false) == LinkQuality::Unknown);
    CHECK(classifyLinkQuality(unknownSample, true) == LinkQuality::Unknown);
    CHECK(linkQualityId(LinkQuality::Unknown) == QStringLiteral("unknown"));

    StreamMetricsSample excellentSample;
    excellentSample.packetLossPercent = 0.0;
    excellentSample.estimatedRttMs = 10.0;
    excellentSample.estimatedRttVarianceMs = 2.0;
    excellentSample.averageDecodeTimeMs = 3.5;
    excellentSample.targetFrameTimeMs = 16.67;
    CHECK(classifyLinkQuality(excellentSample, true) == LinkQuality::Excellent);
    CHECK(linkQualityId(LinkQuality::Excellent) == QStringLiteral("excellent"));

    StreamMetricsSample goodSample = excellentSample;
    goodSample.estimatedRttMs = 30.0;
    CHECK(classifyLinkQuality(goodSample, true) == LinkQuality::Good);

    StreamMetricsSample fairSample = excellentSample;
    fairSample.packetLossPercent = 1.5;
    CHECK(classifyLinkQuality(fairSample, true) == LinkQuality::Fair);

    StreamMetricsSample poorLossSample = excellentSample;
    poorLossSample.packetLossPercent = 4.0;
    CHECK(classifyLinkQuality(poorLossSample, true) == LinkQuality::Poor);

    StreamMetricsSample poorDecodeSample = excellentSample;
    poorDecodeSample.averageDecodeTimeMs = 16.0;
    CHECK(classifyLinkQuality(poorDecodeSample, true) == LinkQuality::Poor);

    // Adaptive bitrate hysteresis: single spike holds steady; sustained loss steps down;
    // cooldown blocks premature recovery; recovery is gradual after cooldown expires.
    AdaptiveBitrateConfig cfg;
    cfg.minBitrateMbps = 2.0;
    cfg.maxBitrateMbps = 50.0;
    cfg.cooldownSamples = 3;
    AdaptiveBitrateState state;
    state.targetBitrateMbps = 30.0;

    StreamMetricsSample spike;
    spike.averageBitrateMbps = 28.0;
    spike.packetLossPercent = 4.0;
    spike.estimatedRttMs = -1.0;
    spike.estimatedRttVarianceMs = -1.0;
    spike.averageDecodeTimeMs = -1.0;
    CHECK(qFuzzyCompare(evaluateAdaptiveBitrate(spike, cfg, state), 30.0));
    const double afterDegrade = evaluateAdaptiveBitrate(spike, cfg, state);
    CHECK(afterDegrade < 30.0 && afterDegrade >= 2.0);
    CHECK(state.cooldownRemaining == 3);

    // Unknown (-1.0) sample must never falsely degrade or advance recovery.
    CHECK(qFuzzyCompare(evaluateAdaptiveBitrate(unknownSample, cfg, state), afterDegrade));
    CHECK(state.cooldownRemaining == 3);

    StreamMetricsSample healthy;
    healthy.packetLossPercent = 0.0;
    healthy.estimatedRttMs = 12.0;
    healthy.estimatedRttVarianceMs = 2.0;
    healthy.averageDecodeTimeMs = 4.0;
    // Cooldown (3) + recoverSamplesRequired - 1 (4) = 7 healthy samples hold steady.
    for (int i = 0; i < 7; ++i) {
        CHECK(qFuzzyCompare(evaluateAdaptiveBitrate(healthy, cfg, state), afterDegrade));
    }
    CHECK(evaluateAdaptiveBitrate(healthy, cfg, state) > afterDegrade);

    // NaN / Inf sanitization safety.
    AdaptiveBitrateState badState;
    badState.targetBitrateMbps = std::numeric_limits<double>::quiet_NaN();
    StreamMetricsSample nanSample;
    nanSample.packetLossPercent = std::numeric_limits<double>::quiet_NaN();
    nanSample.estimatedRttMs = std::numeric_limits<double>::infinity();
    nanSample.estimatedRttVarianceMs = std::numeric_limits<double>::quiet_NaN();
    nanSample.averageDecodeTimeMs = std::numeric_limits<double>::infinity();
    const double sanitized = evaluateAdaptiveBitrate(nanSample, cfg, badState);
    CHECK(std::isfinite(sanitized) && sanitized >= cfg.minBitrateMbps && sanitized <= cfg.maxBitrateMbps);

    CHECK(computeReconnectBackoffMs(0) == 1000);
    CHECK(computeReconnectBackoffMs(1) == 2000);
    CHECK(computeReconnectBackoffMs(5) == 15000);
    CHECK(computeReconnectBackoffMs(6) == -1);

    // Deterministic CPU micro-benchmark for CI visibility (logic only; not GPU hardware).
    const auto t0 = std::chrono::steady_clock::now();
    volatile double sink = 0.0;
    for (int i = 0; i < 20000; ++i) {
        sink += evaluateAdaptiveBitrate(healthy, cfg, state);
    }
    const auto elapsedUs = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - t0).count();
    qInfo().noquote() << QStringLiteral("BENCH adaptiveBitrate 20000 ops: %1 us (sink=%2)")
                             .arg(elapsedUs).arg(static_cast<double>(sink), 0, 'f', 1);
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
    testLaunchUriAndInvitePeerSecurity();
    testGitHubUpdateUrlAllowlist();
    testBandwidthTrackerReal();
    testStreamAdvisorAndBenchmarks();

    if (g_failures > 0) {
        qCritical().noquote() << QStringLiteral("Desktop unit tests FAILED (%1 failure(s)).").arg(g_failures);
        return 1;
    }
    qInfo().noquote() << QStringLiteral("Desktop unit tests PASSED.");
    return 0;
}
