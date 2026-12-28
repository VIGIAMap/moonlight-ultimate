import test from "node:test";
import assert from "node:assert/strict";
import { parseInvite, isValidIpLiteral, sanitizeDeviceName } from "../.test-dist/invite.js";
import { evaluateStreamFit } from "../.test-dist/stream-fit.js";
import { defaultSignalingUrl } from "../.test-dist/signaling.js";

test("parseInvite accepts valid LAN + Tailscale invite", () => {
  const res = parseInvite(
    "luar://pair?lan=192.168.1.23&ts=100.64.12.5&port=47995&token=0123456789ABCDEF0123456789abcdef&name=Meu%20PC",
  );
  assert.equal(res.valid, true);
  assert.equal(res.lanIp, "192.168.1.23");
  assert.equal(res.tailscaleIp, "100.64.12.5");
  assert.equal(res.port, 47995);
  assert.equal(res.token, "0123456789abcdef0123456789abcdef");
  assert.equal(res.hostName, "Meu PC");
});

test("parseInvite rejects invalid tokens, ports, schemes, and IPs", () => {
  assert.equal(parseInvite("https://pair?lan=192.168.1.1&port=47995&token=0123456789abcdef").valid, false);
  assert.equal(parseInvite("luar://pair?lan=192.168.1.1&port=47995&token=short").valid, false);
  assert.equal(parseInvite("luar://pair?lan=192.168.1.1&port=70000&token=0123456789abcdef").valid, false);
  assert.equal(parseInvite("luar://pair?lan=evil.example&port=47995&token=0123456789abcdef").valid, false);
  assert.equal(isValidIpLiteral("999.1.1.1"), false);
  assert.equal(isValidIpLiteral("192.168.1.23"), true);
});

test("sanitizeDeviceName strips control chars and truncates", () => {
  assert.equal(sanitizeDeviceName("  Host\n\tName  "), "HostName");
  assert.equal(sanitizeDeviceName(""), "PC Host");
  assert.equal(sanitizeDeviceName("x".repeat(80)).length, 48);
});

test("evaluateStreamFit classifies bitrate tiers", () => {
  assert.equal(evaluateStreamFit(8000).tier, "ok");
  assert.equal(evaluateStreamFit(20000).tier, "accent");
  assert.equal(evaluateStreamFit(45000).tier, "warn");
});

test("defaultSignalingUrl auto-detects bridge origin vs dev server", () => {
  assert.equal(
    defaultSignalingUrl({ protocol: "http:", host: "127.0.0.1:48000", port: "48000" }),
    "ws://127.0.0.1:48000/ws",
  );
  assert.equal(
    defaultSignalingUrl({ protocol: "https:", host: "play.example.com", port: "" }),
    "wss://play.example.com/ws",
  );
  assert.equal(
    defaultSignalingUrl({ protocol: "http:", host: "127.0.0.1:5173", port: "5173" }),
    "ws://127.0.0.1:48000/ws",
  );
  assert.equal(defaultSignalingUrl(undefined), "ws://127.0.0.1:48000/ws");
});
