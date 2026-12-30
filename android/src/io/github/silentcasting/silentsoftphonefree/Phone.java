// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

package io.github.silentcasting.silentsoftphonefree;

import android.app.Activity;
import android.app.KeyguardManager;
import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.Intent;
import android.media.AudioManager;
import android.media.ToneGenerator;
import android.net.Uri;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.View;
import android.view.Window;
import android.view.WindowInsetsController;

import androidx.core.content.FileProvider;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.ByteBuffer;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;

/**
 * Meeting point of the Qt app and Android. Mobile_android.cpp calls the public methods from
 * Qt's thread; they continue on Android's UI thread, where all the state here lives.
 */
public final class Phone
{
    static final String TAG = "SilentSoftphone";

    // The same numbers as in Mobile_android.cpp.
    static final int NO_CALL = 0;
    static final int ALERTING = 1;
    static final int CONNECTING = 2;
    static final int ACTIVE = 3;
    static final int HELD = 4;

    private static final int MAX_CERTIFICATE_BYTES = 1024 * 1024;
    private static final int KEY_TONE_VOLUME = 60; // percent
    private static final int KEY_TONE_MS = 120;

    private static final Handler ui = new Handler(Looper.getMainLooper());

    private static PhoneActivity activity;
    private static Context context;
    private static boolean running;     // the Qt side is up and its callbacks can be called
    private static boolean quitting;
    private static boolean visible;
    private static boolean locked;

    private static boolean backgroundCalls;
    private static boolean registered;
    private static String registrationText = "";

    private static int callState = NO_CALL;
    private static String callerName = "";
    private static String callerNumber = "";
    private static long answeredAt;     // System.currentTimeMillis(), 0 before the answer

    private static boolean darkTheme;
    private static int barColor;
    private static ToneGenerator keyTones;
    private static CallAudio audio;
    private static Ringer ringer;
    private static NetworkMonitor network;

    private Phone() {}

    // ---- Implemented in Mobile_android.cpp

    private static native void onAnswer();
    private static native void onHangup();
    private static native void onQuit();
    private static native void onNetworkChanged();
    private static native void onPermissionsChanged();
    private static native void onLockedChanged(boolean locked);
    private static native void onAudioRoutesChanged(String routes, String current);
    private static native void onCertificateChosen(String path);

    // ---- Called from Mobile_android.cpp

    public static void start(boolean background)
    {
        ui.post(() -> {
            running = true;
            backgroundCalls = background;
            network = new NetworkMonitor(context, () -> onNetworkChanged());
            CallService.refresh(context);
        });
    }

    public static void stop()
    {
        ui.post(() -> {
            running = false;
            quitting = true;
            applyCall(NO_CALL, "", "", false);
            network.close();
            CallService.stop(context);
        });
    }

    public static void setBackgroundCalls(boolean enabled)
    {
        ui.post(() -> {
            backgroundCalls = enabled;
            CallService.refresh(context);
        });
    }

    public static void registrationChanged(boolean isRegistered, String text)
    {
        ui.post(() -> {
            registered = isRegistered;
            registrationText = text;
            if (running)
                CallService.refresh(context);
        });
    }

    public static void callChanged(int state, String name, String number, boolean ring)
    {
        ui.post(() -> applyCall(state, name, number, ring));
    }

    public static void missedCall(String caller)
    {
        ui.post(() -> {
            if (!visible)
                Notifications.showMissedCall(context, caller);
        });
    }

    public static void selectAudioRoute(String route)
    {
        ui.post(() -> {
            if (audio != null)
                audio.select(route);
        });
    }

    public static void playKeyTone(String key)
    {
        ui.post(() -> {
            try {
                if (keyTones == null)
                    keyTones = new ToneGenerator(AudioManager.STREAM_DTMF, KEY_TONE_VOLUME);
                keyTones.startTone("0123456789*#ABCD".indexOf(key), KEY_TONE_MS); // TONE_DTMF_0 is 0 and so on
            } catch (RuntimeException e) {
                Log.w(TAG, "no key tones", e);
            }
        });
    }

    public static void setTheme(boolean dark, int color)
    {
        ui.post(() -> {
            darkTheme = dark;
            barColor = color;
            applyTheme();
        });
    }

    public static void moveToBackground()
    {
        ui.post(() -> {
            if (activity != null)
                activity.moveTaskToBack(true);
        });
    }

    public static void shareFile(String path)
    {
        ui.post(() -> {
            final Uri uri = FileProvider.getUriForFile(context, context.getPackageName() + ".qtprovider", new File(path));
            final Intent send = new Intent(Intent.ACTION_SEND)
                    .setType("text/plain")
                    .putExtra(Intent.EXTRA_STREAM, uri)
                    .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            openScreen(Intent.createChooser(send, null));
        });
    }

    public static void chooseCertificate()
    {
        ui.post(() -> {
            if (activity == null)
                return;
            // Certificates have several MIME types and phones rarely know them, so show all files.
            final Intent open = new Intent(Intent.ACTION_OPEN_DOCUMENT)
                    .addCategory(Intent.CATEGORY_OPENABLE)
                    .setType("*/*");
            try {
                activity.startActivityForResult(open, PhoneActivity.REQUEST_CERTIFICATE);
            } catch (ActivityNotFoundException e) {
                Log.w(TAG, "no app can show files", e);
            }
        });
    }

    public static String permissionStatus(String name)
    {
        return AppPermissions.status(context, activity, name);
    }

    public static void requestPermission(String name)
    {
        ui.post(() -> {
            if (activity != null)
                AppPermissions.request(activity, name);
        });
    }

    public static void openSettings(String name)
    {
        ui.post(() -> AppPermissions.openSettings(context, name));
    }

    // ---- Called from the activity, the service and the notifications, on the UI thread

    static void attach(PhoneActivity newActivity)
    {
        activity = newActivity;
        context = newActivity.getApplicationContext();
        quitting = false;
        Notifications.createChannels(context);
    }

    static void detach(PhoneActivity oldActivity)
    {
        if (activity == oldActivity)
            activity = null;
    }

    static void setVisible(boolean isVisible)
    {
        visible = isVisible;
        updateLocked();
        applyTheme();
        if (!running)
            return;
        if (visible)
            onPermissionsChanged(); // the user may come back from the system settings
        updateIncomingNotification();
        CallService.refresh(context); // the microphone may be claimed only from the screen
    }

    static void updateLocked()
    {
        if (context == null)
            return;
        final boolean isLocked = context.getSystemService(KeyguardManager.class).isKeyguardLocked();
        if (locked == isLocked)
            return;
        locked = isLocked;
        if (running)
            onLockedChanged(locked);
    }

    static void answer()
    {
        if (running && callState == ALERTING)
            onAnswer();
    }

    static void hangup()
    {
        if (running && callState != NO_CALL)
            onHangup();
    }

    static void quit()
    {
        quitting = true;
        if (running)
            onQuit();
    }

    static void permissionsAnswered()
    {
        if (!running)
            return;
        onPermissionsChanged();
        CallService.refresh(context); // a call that is running may use the microphone from now on
    }

    static void audioRoutesChanged(String routes, String current)
    {
        if (running)
            onAudioRoutesChanged(routes, current);
    }

    static boolean isQuitting() { return quitting; }
    static boolean isVisible() { return visible; }
    static boolean wantsService() { return running && !quitting && (backgroundCalls || callState != NO_CALL); }
    static boolean isRegistered() { return registered; }
    static String registrationText() { return registrationText; }
    static int callState() { return callState; }
    static String callerName() { return callerName; }
    static String callerNumber() { return callerNumber; }
    static long answeredAt() { return answeredAt; }

    /**
     * Copies the chosen file: Android ends the access to the original with this screen. The
     * name depends on the content, so accounts with different certificates keep their own.
     */
    static void saveCertificate(Uri uri)
    {
        final File part = new File(context.getFilesDir(), "pbx-ca.part");
        final File file;
        try (InputStream in = context.getContentResolver().openInputStream(uri);
             OutputStream out = new FileOutputStream(part)) {
            if (in == null)
                throw new IOException("the file can't be read");
            final MessageDigest digest = MessageDigest.getInstance("SHA-256");
            final byte[] buffer = new byte[8192];
            int total = 0;
            for (int count = in.read(buffer); count >= 0; count = in.read(buffer)) {
                total += count;
                if (total > MAX_CERTIFICATE_BYTES)
                    throw new IOException("the file is too large for a certificate");
                out.write(buffer, 0, count);
                digest.update(buffer, 0, count);
            }
            file = new File(context.getFilesDir(),
                            String.format("pbx-ca-%08x.crt", ByteBuffer.wrap(digest.digest()).getInt()));
        } catch (IOException | SecurityException | NoSuchAlgorithmException e) {
            Log.w(TAG, "the certificate could not be copied", e);
            part.delete();
            return;
        }
        if (part.renameTo(file) && running)
            onCertificateChosen(file.getAbsolutePath());
    }

    static void openScreen(Intent intent)
    {
        try {
            final Activity from = activity;
            if (from != null)
                from.startActivity(intent);
            else
                context.startActivity(intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
        } catch (ActivityNotFoundException e) {
            Log.w(TAG, "no screen for " + intent.getAction(), e);
        }
    }

    private static void applyCall(int state, String name, String number, boolean ring)
    {
        final boolean answered = state == ACTIVE || state == HELD;
        callState = state;
        callerName = name;
        callerNumber = number;
        if (!answered)
            answeredAt = 0;
        else if (answeredAt == 0)
            answeredAt = System.currentTimeMillis();

        if (state == ALERTING) {
            if (ringer == null) {
                ringer = new Ringer(context);
                ringer.start(ring);
            } else {
                ringer.setEnabled(ring);
            }
        } else if (ringer != null) {
            ringer.stop();
            ringer = null;
        }

        final boolean talking = state != NO_CALL && state != ALERTING;
        if (talking && audio == null) {
            audio = new CallAudio(context);
        } else if (!talking && audio != null) {
            audio.close();
            audio = null;
        }

        if (activity != null) {
            // Over the lock screen only for the length of the call.
            activity.setShowWhenLocked(state != NO_CALL);
            activity.setTurnScreenOn(state == ALERTING);
            if (state == NO_CALL && locked)
                activity.moveTaskToBack(true); // back to the lock screen
            activity.setVolumeControlStream(talking ? AudioManager.STREAM_VOICE_CALL
                                                    : AudioManager.USE_DEFAULT_STREAM_TYPE);
        }
        updateLocked();
        updateIncomingNotification();
        if (running)
            CallService.refresh(context);
    }

    // The clock and the navigation bar must be seen on the app's own colors.
    @SuppressWarnings("deprecation") // the calls for Android 14 and older
    private static void applyTheme()
    {
        if (activity == null)
            return;
        final Window window = activity.getWindow();
        if (Build.VERSION.SDK_INT < 35) { // later versions show what the app draws behind the bars
            window.setStatusBarColor(barColor);
            window.setNavigationBarColor(barColor);
        }
        if (Build.VERSION.SDK_INT >= 30) {
            final int darkIcons = WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS
                    | WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS;
            window.getInsetsController().setSystemBarsAppearance(darkTheme ? 0 : darkIcons, darkIcons);
        } else {
            final int darkIcons = View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR | View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR;
            final View view = window.getDecorView();
            final int others = view.getSystemUiVisibility() & ~darkIcons;
            view.setSystemUiVisibility(darkTheme ? others : others | darkIcons);
        }
    }

    // With the app on the screen its own call card is enough.
    private static void updateIncomingNotification()
    {
        if (callState == ALERTING && !visible)
            Notifications.showIncomingCall(context, callerName, callerNumber);
        else
            Notifications.cancelIncomingCall(context);
    }
}
