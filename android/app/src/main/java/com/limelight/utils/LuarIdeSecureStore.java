package com.limelight.utils;

import android.content.Context;
import android.content.SharedPreferences;
import android.os.Build;
import android.security.keystore.KeyGenParameterSpec;
import android.security.keystore.KeyInfo;
import android.security.keystore.KeyProperties;
import android.util.Base64;

import java.nio.charset.StandardCharsets;
import java.security.KeyStore;
import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;

import javax.crypto.Cipher;
import javax.crypto.KeyGenerator;
import javax.crypto.SecretKey;
import javax.crypto.SecretKeyFactory;
import javax.crypto.spec.GCMParameterSpec;

/**
 * Credential and TLS pin storage for IDE Companion.
 *
 * Security invariants (API 21+ compatible):
 * - Never writes plaintext PINs to SharedPreferences or disk.
 * - On Android API 23+, wraps PINs with AES-256-GCM inside AndroidKeyStore.
 *   Note: AndroidKeyStore is NOT guaranteed to be hardware-backed on every device;
 *   call {@link #inspectKeyProtectionLevel()} to verify TEE/StrongBox vs software backing.
 * - Automatically migrates and permanently removes legacy plaintext "ide_pc_pin_<uuid>" keys.
 * - If AndroidKeyStore is unavailable (or API 21–22), keeps PIN strictly in process memory.
 */
public final class LuarIdeSecureStore implements LuarIdeClient.TrustStore {
    public enum KeyProtectionLevel {
        MEMORY_ONLY,
        KEYSTORE_SOFTWARE,
        KEYSTORE_HARDWARE_TEE,
        KEYSTORE_HARDWARE_STRONGBOX,
        KEYSTORE_HARDWARE_UNKNOWN,
        KEYSTORE_UNKNOWN
    }
    private static final String PREFS_NAME = "luar_play_ui";
    private static final String KEYSTORE_PROVIDER = "AndroidKeyStore";
    private static final String KEY_ALIAS = "luar_play_ide_pin_key_v1";
    private static final String CIPHER_ALGO = "AES/GCM/NoPadding";
    private static final int GCM_TAG_BITS = 128;

    private static final String KEY_LEGACY_PIN_PREFIX = "ide_pc_pin_";
    private static final String KEY_ENC_PIN_PREFIX = "ide_pc_pin_enc_";
    private static final String KEY_CERT_FP_PREFIX = "ide_tls_fp_";
    private static final String KEY_MIN_PROTO_PREFIX = "ide_min_proto_";
    private static final String KEY_ALLOW_LEGACY_V1 = "ide_allow_legacy_v1_explicit";

    private static final Map<String, String> MEMORY_PINS = new ConcurrentHashMap<>();

    private final Context appContext;

    public LuarIdeSecureStore(Context context) {
        this.appContext = context == null ? null : context.getApplicationContext();
    }

    private SharedPreferences prefs() {
        return appContext == null ? null : appContext.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE);
    }

    private static SecretKey getOrCreateKey() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.M) {
            return null;
        }
        try {
            KeyStore ks = KeyStore.getInstance(KEYSTORE_PROVIDER);
            ks.load(null);
            if (ks.containsAlias(KEY_ALIAS)) {
                KeyStore.Entry entry = ks.getEntry(KEY_ALIAS, null);
                if (entry instanceof KeyStore.SecretKeyEntry) {
                    return ((KeyStore.SecretKeyEntry) entry).getSecretKey();
                }
            }
            KeyGenerator kg = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, KEYSTORE_PROVIDER);
            kg.init(new KeyGenParameterSpec.Builder(
                    KEY_ALIAS,
                    KeyProperties.PURPOSE_ENCRYPT | KeyProperties.PURPOSE_DECRYPT)
                    .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
                    .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
                    .setKeySize(256)
                    .build());
            return kg.generateKey();
        } catch (Exception ignored) {
            return null;
        }
    }

    private static String encryptWithKeyStore(String plaintext) {
        SecretKey key = getOrCreateKey();
        if (key == null || plaintext == null) {
            return null;
        }
        try {
            Cipher cipher = Cipher.getInstance(CIPHER_ALGO);
            cipher.init(Cipher.ENCRYPT_MODE, key);
            byte[] iv = cipher.getIV();
            byte[] ct = cipher.doFinal(plaintext.getBytes(StandardCharsets.UTF_8));
            return Base64.encodeToString(iv, Base64.NO_WRAP) + ":" + Base64.encodeToString(ct, Base64.NO_WRAP);
        } catch (Exception ignored) {
            return null;
        }
    }

    private static String decryptWithKeyStore(String encoded) {
        if (encoded == null || !encoded.contains(":")) {
            return "";
        }
        SecretKey key = getOrCreateKey();
        if (key == null) {
            return "";
        }
        try {
            int sep = encoded.indexOf(':');
            byte[] iv = Base64.decode(encoded.substring(0, sep), Base64.NO_WRAP);
            byte[] ct = Base64.decode(encoded.substring(sep + 1), Base64.NO_WRAP);
            Cipher cipher = Cipher.getInstance(CIPHER_ALGO);
            cipher.init(Cipher.DECRYPT_MODE, key, new GCMParameterSpec(GCM_TAG_BITS, iv));
            return new String(cipher.doFinal(ct), StandardCharsets.UTF_8);
        } catch (Exception ignored) {
            return "";
        }
    }

    public String getPin(String computerUuid) {
        if (computerUuid == null || computerUuid.trim().isEmpty()) {
            return "";
        }
        String key = computerUuid.trim();
        SharedPreferences p = prefs();
        if (p != null) {
            String legacyKey = KEY_LEGACY_PIN_PREFIX + key;
            if (p.contains(legacyKey)) {
                String legacyPin = p.getString(legacyKey, "");
                p.edit().remove(legacyKey).apply();
                if (legacyPin != null && !legacyPin.trim().isEmpty()) {
                    savePin(key, legacyPin.trim());
                    return legacyPin.trim();
                }
            }
            String enc = p.getString(KEY_ENC_PIN_PREFIX + key, "");
            if (enc != null && !enc.isEmpty()) {
                String dec = decryptWithKeyStore(enc);
                if (!dec.isEmpty()) {
                    return dec;
                }
            }
        }
        String mem = MEMORY_PINS.get(key);
        return mem == null ? "" : mem;
    }

    public void savePin(String computerUuid, String pin) {
        if (computerUuid == null || computerUuid.trim().isEmpty()) {
            return;
        }
        String key = computerUuid.trim();
        String cleanPin = pin == null ? "" : pin.trim();
        SharedPreferences p = prefs();
        if (p != null) {
            // Permanently remove any legacy plaintext key.
            p.edit().remove(KEY_LEGACY_PIN_PREFIX + key).apply();
        }
        if (cleanPin.isEmpty()) {
            MEMORY_PINS.remove(key);
            if (p != null) {
                p.edit().remove(KEY_ENC_PIN_PREFIX + key).apply();
            }
            return;
        }
        String encrypted = encryptWithKeyStore(cleanPin);
        if (encrypted != null && p != null) {
            MEMORY_PINS.remove(key);
            p.edit().putString(KEY_ENC_PIN_PREFIX + key, encrypted).apply();
        } else {
            // Zero plaintext fallback: keep strictly in process memory.
            MEMORY_PINS.put(key, cleanPin);
            if (p != null) {
                p.edit().remove(KEY_ENC_PIN_PREFIX + key).apply();
            }
        }
    }

    public void clearPin(String computerUuid) {
        savePin(computerUuid, "");
    }

    @Override
    public String getPinnedFingerprint(String hostKey) {
        SharedPreferences p = prefs();
        if (p == null || hostKey == null || hostKey.trim().isEmpty()) {
            return "";
        }
        String val = p.getString(KEY_CERT_FP_PREFIX + hostKey.trim(), "");
        return val == null ? "" : val;
    }

    @Override
    public void setPinnedFingerprint(String hostKey, String sha256Hex) {
        SharedPreferences p = prefs();
        if (p == null || hostKey == null || hostKey.trim().isEmpty()) {
            return;
        }
        if (sha256Hex == null || sha256Hex.trim().isEmpty()) {
            p.edit().remove(KEY_CERT_FP_PREFIX + hostKey.trim()).apply();
        } else {
            p.edit().putString(KEY_CERT_FP_PREFIX + hostKey.trim(),
                    sha256Hex.trim().toLowerCase(java.util.Locale.ROOT)).apply();
        }
    }

    @Override
    public int getMinProtocol(String hostKey) {
        SharedPreferences p = prefs();
        if (p == null || hostKey == null || hostKey.trim().isEmpty()) {
            return 0;
        }
        return p.getInt(KEY_MIN_PROTO_PREFIX + hostKey.trim(), 0);
    }

    @Override
    public void setMinProtocol(String hostKey, int minProtocol) {
        SharedPreferences p = prefs();
        if (p == null || hostKey == null || hostKey.trim().isEmpty()) {
            return;
        }
        int existing = p.getInt(KEY_MIN_PROTO_PREFIX + hostKey.trim(), 0);
        if (minProtocol > existing) {
            p.edit().putInt(KEY_MIN_PROTO_PREFIX + hostKey.trim(), minProtocol).apply();
        }
    }

    /**
     * Pure testable classifier mapping Android API version and KeyInfo values
     * to an honest KeyProtectionLevel without over-claiming hardware backing.
     */
    static KeyProtectionLevel classifyAndroidKeySecurityLevel(int sdkInt,
                                                              int keyInfoSecurityLevel,
                                                              boolean legacyInsideHardware) {
        if (sdkInt < Build.VERSION_CODES.M) {
            return KeyProtectionLevel.MEMORY_ONLY;
        }
        if (sdkInt >= 31) {
            // KeyProperties.SECURITY_LEVEL_STRONGBOX == 2
            if (keyInfoSecurityLevel == 2) {
                return KeyProtectionLevel.KEYSTORE_HARDWARE_STRONGBOX;
            }
            // KeyProperties.SECURITY_LEVEL_TRUSTED_ENVIRONMENT == 1
            if (keyInfoSecurityLevel == 1) {
                return KeyProtectionLevel.KEYSTORE_HARDWARE_TEE;
            }
            // KeyProperties.SECURITY_LEVEL_UNKNOWN_SECURE == -1 (hardware-backed, exact tier unspecified)
            if (keyInfoSecurityLevel == -1) {
                return KeyProtectionLevel.KEYSTORE_HARDWARE_UNKNOWN;
            }
            // SOFTWARE == 0
            if (keyInfoSecurityLevel == 0) {
                return KeyProtectionLevel.KEYSTORE_SOFTWARE;
            }
            return KeyProtectionLevel.KEYSTORE_UNKNOWN;
        }
        // API 23–30: isInsideSecureHardware() confirms hardware backing without distinguishing TEE vs StrongBox.
        return legacyInsideHardware
                ? KeyProtectionLevel.KEYSTORE_HARDWARE_UNKNOWN
                : KeyProtectionLevel.KEYSTORE_SOFTWARE;
    }

    /**
     * Inspects whether the IDE Companion AES key is actually backed by TEE/StrongBox
     * hardware or software-only AndroidKeyStore (or memory-only on API 21–22).
     */
    @SuppressWarnings("deprecation")
    public KeyProtectionLevel inspectKeyProtectionLevel() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.M) {
            return KeyProtectionLevel.MEMORY_ONLY;
        }
        SecretKey key = getOrCreateKey();
        if (key == null) {
            return KeyProtectionLevel.MEMORY_ONLY;
        }
        try {
            SecretKeyFactory factory = SecretKeyFactory.getInstance(key.getAlgorithm(), KEYSTORE_PROVIDER);
            KeyInfo info = (KeyInfo) factory.getKeySpec(key, KeyInfo.class);
            if (info == null) {
                return KeyProtectionLevel.KEYSTORE_UNKNOWN;
            }
            if (Build.VERSION.SDK_INT >= 31) {
                return classifyAndroidKeySecurityLevel(
                        Build.VERSION.SDK_INT, info.getSecurityLevel(), false);
            }
            return classifyAndroidKeySecurityLevel(
                    Build.VERSION.SDK_INT, -99, info.isInsideSecureHardware());
        } catch (Exception ignored) {
            return KeyProtectionLevel.KEYSTORE_UNKNOWN;
        }
    }

    static String describeKeyProtectionLevel(KeyProtectionLevel level) {
        if (level == KeyProtectionLevel.KEYSTORE_HARDWARE_STRONGBOX) {
            return "AndroidKeyStore (StrongBox hardware)";
        }
        if (level == KeyProtectionLevel.KEYSTORE_HARDWARE_TEE) {
            return "AndroidKeyStore (TEE hardware)";
        }
        if (level == KeyProtectionLevel.KEYSTORE_HARDWARE_UNKNOWN) {
            return "AndroidKeyStore (hardware-backed, level unspecified)";
        }
        if (level == KeyProtectionLevel.KEYSTORE_SOFTWARE) {
            return "AndroidKeyStore (software-backed)";
        }
        if (level == KeyProtectionLevel.MEMORY_ONLY) {
            return "memory-only (API < 23 or KeyStore unavailable)";
        }
        return "AndroidKeyStore (backing unknown)";
    }

    public String describeKeyProtectionLevel() {
        return describeKeyProtectionLevel(inspectKeyProtectionLevel());
    }

    @Override
    public boolean isLegacyV1ExplicitlyAllowed() {
        SharedPreferences p = prefs();
        return p != null && p.getBoolean(KEY_ALLOW_LEGACY_V1, false);
    }

    @Override
    public boolean isExplicitFirstTrustRequired() {
        return true;
    }

    public void setLegacyV1ExplicitlyAllowed(boolean allow) {
        SharedPreferences p = prefs();
        if (p != null) {
            p.edit().putBoolean(KEY_ALLOW_LEGACY_V1, allow).apply();
        }
    }
}
