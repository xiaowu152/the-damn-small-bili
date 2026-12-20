package org.damnsmall.bili;

import android.content.Context;
import android.os.Build;
import android.security.KeyPairGeneratorSpec;
import android.security.keystore.KeyGenParameterSpec;
import android.security.keystore.KeyProperties;
import android.util.Base64;

import java.math.BigInteger;
import java.security.KeyPairGenerator;
import java.security.KeyStore;
import java.security.PrivateKey;
import java.security.PublicKey;
import java.util.Calendar;
import javax.crypto.Cipher;
import javax.crypto.KeyGenerator;
import javax.crypto.SecretKey;
import javax.crypto.spec.GCMParameterSpec;
import javax.security.auth.x500.X500Principal;

/** Encrypts the Bilibili cookie at rest with an Android Keystore key. */
final class CookieVault {
    private static final String KS = "AndroidKeyStore";
    private static final String ALIAS = "tdsb_cookie_key";

    private CookieVault() { }

    static String encrypt(Context ctx, String plain) {
        if (plain == null || plain.isEmpty()) return "";
        try {
            return Build.VERSION.SDK_INT >= 23 ? encAes(plain) : encRsa(ctx, plain);
        } catch (Throwable t) {
            return null;
        }
    }

    static String decrypt(Context ctx, String enc) {
        if (enc == null || enc.isEmpty()) return "";
        try {
            return Build.VERSION.SDK_INT >= 23 ? decAes(enc) : decRsa(ctx, enc);
        } catch (Throwable t) {
            return null;
        }
    }

    private static SecretKey aesKey() throws Exception {
        KeyStore ks = KeyStore.getInstance(KS);
        ks.load(null);
        if (!ks.containsAlias(ALIAS)) {
            KeyGenerator kg = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, KS);
            kg.init(new KeyGenParameterSpec.Builder(ALIAS,
                    KeyProperties.PURPOSE_ENCRYPT | KeyProperties.PURPOSE_DECRYPT)
                    .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
                    .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
                    .setKeySize(256)
                    .build());
            kg.generateKey();
        }
        return (SecretKey) ks.getKey(ALIAS, null);
    }

    private static String encAes(String plain) throws Exception {
        Cipher c = Cipher.getInstance("AES/GCM/NoPadding");
        c.init(Cipher.ENCRYPT_MODE, aesKey());
        byte[] iv = c.getIV();
        byte[] ct = c.doFinal(plain.getBytes("UTF-8"));
        byte[] out = new byte[1 + iv.length + ct.length];
        out[0] = (byte) iv.length;
        System.arraycopy(iv, 0, out, 1, iv.length);
        System.arraycopy(ct, 0, out, 1 + iv.length, ct.length);
        return Base64.encodeToString(out, Base64.NO_WRAP);
    }

    private static String decAes(String enc) throws Exception {
        byte[] all = Base64.decode(enc, Base64.NO_WRAP);
        if (all.length < 2) throw new Exception("bad blob");
        int ivl = all[0] & 0xff;
        if (ivl < 1 || ivl > 32 || 1 + ivl > all.length) throw new Exception("bad iv");
        byte[] iv = new byte[ivl];
        byte[] ct = new byte[all.length - 1 - ivl];
        System.arraycopy(all, 1, iv, 0, ivl);
        System.arraycopy(all, 1 + ivl, ct, 0, ct.length);
        Cipher c = Cipher.getInstance("AES/GCM/NoPadding");
        c.init(Cipher.DECRYPT_MODE, aesKey(), new GCMParameterSpec(128, iv));
        return new String(c.doFinal(ct), "UTF-8");
    }

    @SuppressWarnings("deprecation")
    private static void rsaKey(Context ctx) throws Exception {
        KeyStore ks = KeyStore.getInstance(KS);
        ks.load(null);
        if (ks.containsAlias(ALIAS)) return;
        Calendar start = Calendar.getInstance();
        Calendar end = Calendar.getInstance();
        end.add(Calendar.YEAR, 10);
        KeyPairGenerator kpg = KeyPairGenerator.getInstance("RSA", KS);
        kpg.initialize(new KeyPairGeneratorSpec.Builder(ctx)
                .setAlias(ALIAS)
                .setSubject(new X500Principal("CN=tdsb"))
                .setSerialNumber(BigInteger.ONE)
                .setStartDate(start.getTime())
                .setEndDate(end.getTime())
                .build());
        kpg.generateKeyPair();
    }

    @SuppressWarnings("deprecation")
    private static String encRsa(Context ctx, String plain) throws Exception {
        rsaKey(ctx);
        KeyStore ks = KeyStore.getInstance(KS);
        ks.load(null);
        PublicKey pub = ks.getCertificate(ALIAS).getPublicKey();
        Cipher c = Cipher.getInstance("RSA/ECB/PKCS1Padding");
        c.init(Cipher.ENCRYPT_MODE, pub);
        return Base64.encodeToString(c.doFinal(plain.getBytes("UTF-8")), Base64.NO_WRAP);
    }

    private static String decRsa(Context ctx, String enc) throws Exception {
        rsaKey(ctx);
        KeyStore ks = KeyStore.getInstance(KS);
        ks.load(null);
        PrivateKey priv = (PrivateKey) ks.getKey(ALIAS, null);
        Cipher c = Cipher.getInstance("RSA/ECB/PKCS1Padding");
        c.init(Cipher.DECRYPT_MODE, priv);
        return new String(c.doFinal(Base64.decode(enc, Base64.NO_WRAP)), "UTF-8");
    }
}
