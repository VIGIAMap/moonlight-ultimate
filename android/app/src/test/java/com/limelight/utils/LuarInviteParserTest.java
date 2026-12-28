package com.limelight.utils;

import org.junit.Test;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

public class LuarInviteParserTest {

    @Test
    public void parsesValidLanAndTailscaleInvite() {
        String uri = "luar://pair?lan=192.168.1.23&ts=100.64.12.5&port=47995&token=0123456789ABCDEF0123456789abcdef&name=Meu%20PC";
        LuarInviteParser.Invite invite = LuarInviteParser.parse(uri);

        assertTrue(invite.valid);
        assertEquals("192.168.1.23", invite.lanIp);
        assertEquals("100.64.12.5", invite.tailscaleIp);
        assertEquals(47995, invite.port);
        assertEquals("0123456789abcdef0123456789abcdef", invite.token);
        assertEquals("Meu PC", invite.hostName);
    }

    @Test
    public void parsesLanOnlyAndTailscaleOnlyInvites() {
        LuarInviteParser.Invite lanOnly = LuarInviteParser.parse(
                "luar://pair?lan=10.0.0.15&port=47995&token=aabbccddeeff00112233445566778899&name=HOME");
        assertTrue(lanOnly.valid);
        assertEquals("10.0.0.15", lanOnly.lanIp);
        assertEquals("", lanOnly.tailscaleIp);

        LuarInviteParser.Invite tsOnly = LuarInviteParser.parse(
                "luar://pair?ts=100.99.1.2&port=48000&token=aabbccddeeff00112233445566778899");
        assertTrue(tsOnly.valid);
        assertEquals("", tsOnly.lanIp);
        assertEquals("100.99.1.2", tsOnly.tailscaleIp);
        assertEquals("PC Host", tsOnly.hostName);
    }

    @Test
    public void rejectsInvalidInvites() {
        assertFalse(LuarInviteParser.parse("https://pair?lan=192.168.1.1&port=47995&token=0123456789abcdef").valid);
        assertFalse(LuarInviteParser.parse("luar://other?lan=192.168.1.1&port=47995&token=0123456789abcdef").valid);
        assertFalse(LuarInviteParser.parse("luar://pair?lan=192.168.1.1&port=47995&token=short").valid);
        assertFalse(LuarInviteParser.parse("luar://pair?lan=192.168.1.1&port=99999&token=0123456789abcdef").valid);
        assertFalse(LuarInviteParser.parse("luar://pair?lan=999.168.1.1&port=47995&token=0123456789abcdef").valid);
        assertFalse(LuarInviteParser.parse("luar://pair?lan=evil.example&port=47995&token=0123456789abcdef").valid);
        assertFalse(LuarInviteParser.parse("luar://pair?port=47995&token=0123456789abcdef").valid);
    }

    @Test
    public void detectsInviteSchemeCaseInsensitive() {
        assertTrue(LuarInviteParser.isInviteUri("luar://pair?lan=192.168.1.1&port=47995&token=0123456789abcdef"));
        assertTrue(LuarInviteParser.isInviteUri("  LUAR://PAIR?lan=192.168.1.1  "));
        assertFalse(LuarInviteParser.isInviteUri("192.168.1.1"));
        assertFalse(LuarInviteParser.isInviteUri(null));
    }

    @Test
    public void buildsValidEscapedPairRequestJson() {
        String json = LuarInviteParser.buildPairRequestJson(
                "0123456789abcdef",
                "4829",
                "Pixel \"Pro\" \\ Test\nDevice");
        assertEquals(
                "{\"token\":\"0123456789abcdef\",\"pin\":\"4829\",\"clientName\":\"Pixel \\\"Pro\\\" \\\\ TestDevice\"}",
                json);
    }
}
