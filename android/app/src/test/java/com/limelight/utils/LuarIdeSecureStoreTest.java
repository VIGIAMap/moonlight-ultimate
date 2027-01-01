package com.limelight.utils;

import org.junit.Test;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

public class LuarIdeSecureStoreTest {

    @Test
    public void classifiesAndroidKeyProtectionLevelsHonestly() {
        // API 21–22: AndroidKeyStore AES-GCM unavailable -> strictly memory-only
        assertEquals(LuarIdeSecureStore.KeyProtectionLevel.MEMORY_ONLY,
                LuarIdeSecureStore.classifyAndroidKeySecurityLevel(21, 2, true));
        assertEquals(LuarIdeSecureStore.KeyProtectionLevel.MEMORY_ONLY,
                LuarIdeSecureStore.classifyAndroidKeySecurityLevel(22, 1, true));

        // API 23–30: KeyInfo.isInsideSecureHardware() confirms hardware without distinguishing TEE vs StrongBox.
        assertEquals(LuarIdeSecureStore.KeyProtectionLevel.KEYSTORE_SOFTWARE,
                LuarIdeSecureStore.classifyAndroidKeySecurityLevel(23, 0, false));
        assertEquals(LuarIdeSecureStore.KeyProtectionLevel.KEYSTORE_HARDWARE_UNKNOWN,
                LuarIdeSecureStore.classifyAndroidKeySecurityLevel(23, 0, true));
        assertEquals(LuarIdeSecureStore.KeyProtectionLevel.KEYSTORE_SOFTWARE,
                LuarIdeSecureStore.classifyAndroidKeySecurityLevel(30, 0, false));

        // API 31+: KeyInfo.getSecurityLevel()
        assertEquals(LuarIdeSecureStore.KeyProtectionLevel.KEYSTORE_HARDWARE_STRONGBOX,
                LuarIdeSecureStore.classifyAndroidKeySecurityLevel(31, 2, false));
        assertEquals(LuarIdeSecureStore.KeyProtectionLevel.KEYSTORE_HARDWARE_TEE,
                LuarIdeSecureStore.classifyAndroidKeySecurityLevel(33, 1, false));
        assertEquals(LuarIdeSecureStore.KeyProtectionLevel.KEYSTORE_HARDWARE_UNKNOWN,
                LuarIdeSecureStore.classifyAndroidKeySecurityLevel(34, -1, false));
        assertEquals(LuarIdeSecureStore.KeyProtectionLevel.KEYSTORE_SOFTWARE,
                LuarIdeSecureStore.classifyAndroidKeySecurityLevel(34, 0, true));
        assertEquals(LuarIdeSecureStore.KeyProtectionLevel.KEYSTORE_UNKNOWN,
                LuarIdeSecureStore.classifyAndroidKeySecurityLevel(34, 99, false));

        assertEquals("AndroidKeyStore (StrongBox hardware)",
                LuarIdeSecureStore.describeKeyProtectionLevel(LuarIdeSecureStore.KeyProtectionLevel.KEYSTORE_HARDWARE_STRONGBOX));
        assertEquals("AndroidKeyStore (TEE hardware)",
                LuarIdeSecureStore.describeKeyProtectionLevel(LuarIdeSecureStore.KeyProtectionLevel.KEYSTORE_HARDWARE_TEE));
        assertEquals("AndroidKeyStore (hardware-backed, level unspecified)",
                LuarIdeSecureStore.describeKeyProtectionLevel(LuarIdeSecureStore.KeyProtectionLevel.KEYSTORE_HARDWARE_UNKNOWN));
        assertEquals("AndroidKeyStore (software-backed)",
                LuarIdeSecureStore.describeKeyProtectionLevel(LuarIdeSecureStore.KeyProtectionLevel.KEYSTORE_SOFTWARE));
        assertEquals("memory-only (API < 23 or KeyStore unavailable)",
                LuarIdeSecureStore.describeKeyProtectionLevel(LuarIdeSecureStore.KeyProtectionLevel.MEMORY_ONLY));
        assertEquals("AndroidKeyStore (backing unknown)",
                LuarIdeSecureStore.describeKeyProtectionLevel(LuarIdeSecureStore.KeyProtectionLevel.KEYSTORE_UNKNOWN));
    }

    @Test
    public void formatFingerprintForVerification_matchesDesktopShortPrefix() {
        String fp = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
        String shortPrefix = LuarIdeProtocol.formatFingerprintShort(fp);
        String fullFormatted = LuarIdeProtocol.formatFingerprintForVerification(fp);

        assertEquals("01:23:45:67:89:AB:CD:EF", shortPrefix);
        assertTrue(fullFormatted.startsWith("0123 4567 89AB CDEF"));
        assertEquals(4, fullFormatted.split("\n").length);
        assertEquals("", LuarIdeProtocol.formatFingerprintForVerification("short"));
    }
}
