package com.limelight.utils;

import java.io.UnsupportedEncodingException;
import java.net.URI;
import java.net.URISyntaxException;
import java.net.URLDecoder;
import java.util.Locale;
import java.util.regex.Pattern;

/**
 * Pure-Java parser and serializer for Parsec-style 1-click pairing invites
 * ({@code luar://pair?lan=...&ts=...&port=47995&token=...&name=...}).
 *
 * Kept free of {@code android.*} imports so it can be exercised directly by JVM unit tests.
 */
public final class LuarInviteParser {
    private static final Pattern TOKEN_PATTERN = Pattern.compile("^[A-Fa-f0-9]{16,64}$");
    private static final Pattern IPV4_PATTERN = Pattern.compile("^(\\d{1,3})\\.(\\d{1,3})\\.(\\d{1,3})\\.(\\d{1,3})$");
    private static final Pattern IPV6_PATTERN = Pattern.compile("^[0-9A-Fa-f:]{2,45}$");
    private static final int MAX_DEVICE_NAME_LEN = 48;

    public static final class Invite {
        public final boolean valid;
        public final String lanIp;
        public final String tailscaleIp;
        public final int port;
        public final String token;
        public final String hostName;
        public final String errorMessage;

        private Invite(boolean valid, String lanIp, String tailscaleIp, int port,
                       String token, String hostName, String errorMessage) {
            this.valid = valid;
            this.lanIp = lanIp == null ? "" : lanIp;
            this.tailscaleIp = tailscaleIp == null ? "" : tailscaleIp;
            this.port = port;
            this.token = token == null ? "" : token;
            this.hostName = hostName == null ? "" : hostName;
            this.errorMessage = errorMessage == null ? "" : errorMessage;
        }

        static Invite ok(String lanIp, String tailscaleIp, int port, String token, String hostName) {
            return new Invite(true, lanIp, tailscaleIp, port, token, hostName, "");
        }

        static Invite error(String message) {
            return new Invite(false, "", "", 0, "", "", message);
        }
    }

    private LuarInviteParser() {
    }

    public static boolean isInviteUri(String raw) {
        if (raw == null) {
            return false;
        }
        return raw.trim().toLowerCase(Locale.ROOT).startsWith("luar://");
    }

    public static Invite parse(String raw) {
        if (raw == null || raw.trim().isEmpty()) {
            return Invite.error("Invalid invite code.");
        }

        final URI uri;
        try {
            uri = new URI(raw.trim());
        } catch (URISyntaxException e) {
            return Invite.error("Invalid invite URI syntax.");
        }

        String scheme = uri.getScheme();
        String host = uri.getHost();
        if (scheme == null || !scheme.equalsIgnoreCase("luar") ||
                host == null || !host.equalsIgnoreCase("pair")) {
            return Invite.error("Invite must start with luar://pair?...");
        }

        String rawQuery = uri.getRawQuery();
        if (rawQuery == null || rawQuery.isEmpty()) {
            return Invite.error("Invite parameters are missing.");
        }

        String lan = "";
        String ts = "";
        String portStr = "";
        String token = "";
        String name = "";

        String[] pairs = rawQuery.split("&");
        for (String pair : pairs) {
            if (pair.isEmpty()) {
                continue;
            }
            int eq = pair.indexOf('=');
            if (eq <= 0) {
                continue;
            }
            String key = urlDecode(pair.substring(0, eq)).trim().toLowerCase(Locale.ROOT);
            String value = urlDecode(pair.substring(eq + 1)).trim();
            if ("lan".equals(key)) {
                lan = value;
            } else if ("ts".equals(key)) {
                ts = value;
            } else if ("port".equals(key)) {
                portStr = value;
            } else if ("token".equals(key)) {
                token = value;
            } else if ("name".equals(key)) {
                name = value;
            }
        }

        if (!TOKEN_PATTERN.matcher(token).matches()) {
            return Invite.error("Invite security token is invalid.");
        }

        final int port;
        try {
            port = Integer.parseInt(portStr);
        } catch (NumberFormatException e) {
            return Invite.error("Invite port is invalid.");
        }
        if (port < 1 || port > 65535) {
            return Invite.error("Invite port is out of range.");
        }

        boolean lanOk = isValidIpLiteral(lan);
        boolean tsOk = isValidIpLiteral(ts);
        if (!lanOk && !tsOk) {
            return Invite.error("Invite does not contain a valid IP address.");
        }

        return Invite.ok(
                lanOk ? lan : "",
                tsOk ? ts : "",
                port,
                token.toLowerCase(Locale.ROOT),
                sanitizeDeviceName(name, "PC Host"));
    }

    public static String sanitizeDeviceName(String raw, String fallback) {
        if (raw == null) {
            return fallback;
        }
        StringBuilder sb = new StringBuilder(Math.min(raw.length(), MAX_DEVICE_NAME_LEN));
        for (int i = 0; i < raw.length() && sb.length() < MAX_DEVICE_NAME_LEN; i++) {
            char ch = raw.charAt(i);
            if (ch >= 0x20 && ch != 0x7F) {
                sb.append(ch);
            }
        }
        String cleaned = sb.toString().trim();
        return cleaned.isEmpty() ? fallback : cleaned;
    }

    public static boolean isValidIpLiteral(String value) {
        if (value == null || value.isEmpty()) {
            return false;
        }
        String candidate = value;
        if (candidate.startsWith("[") && candidate.endsWith("]") && candidate.length() > 2) {
            candidate = candidate.substring(1, candidate.length() - 1);
        }
        java.util.regex.Matcher v4 = IPV4_PATTERN.matcher(candidate);
        if (v4.matches()) {
            for (int i = 1; i <= 4; i++) {
                int octet = Integer.parseInt(v4.group(i));
                if (octet < 0 || octet > 255) {
                    return false;
                }
            }
            return true;
        }
        return candidate.contains(":") && IPV6_PATTERN.matcher(candidate).matches() &&
                !candidate.contains(":::");
    }

    public static String buildPairRequestJson(String token, String pin, String clientName) {
        String safeName = sanitizeDeviceName(clientName, "Luar Play Android");
        return "{\"token\":\"" + escapeJson(token == null ? "" : token) +
                "\",\"pin\":\"" + escapeJson(pin == null ? "" : pin) +
                "\",\"clientName\":\"" + escapeJson(safeName) + "\"}";
    }

    private static String urlDecode(String value) {
        try {
            return URLDecoder.decode(value, "UTF-8");
        } catch (UnsupportedEncodingException | IllegalArgumentException e) {
            return value;
        }
    }

    private static String escapeJson(String input) {
        StringBuilder sb = new StringBuilder(input.length() + 8);
        for (int i = 0; i < input.length(); i++) {
            char ch = input.charAt(i);
            switch (ch) {
                case '\\':
                    sb.append("\\\\");
                    break;
                case '"':
                    sb.append("\\\"");
                    break;
                case '\b':
                    sb.append("\\b");
                    break;
                case '\f':
                    sb.append("\\f");
                    break;
                case '\n':
                    sb.append("\\n");
                    break;
                case '\r':
                    sb.append("\\r");
                    break;
                case '\t':
                    sb.append("\\t");
                    break;
                default:
                    if (ch < 0x20) {
                        sb.append(String.format(Locale.ROOT, "\\u%04x", (int) ch));
                    } else {
                        sb.append(ch);
                    }
                    break;
            }
        }
        return sb.toString();
    }
}
