// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

package io.github.silentcasting.silentsoftphonefree;

import android.app.Notification;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.pm.ServiceInfo;
import android.Manifest;
import android.net.wifi.WifiManager;
import android.os.Build;
import android.os.IBinder;
import android.os.PowerManager;
import android.util.Log;

/**
 * Keeps the app running when it is not on the screen: Android leaves an app with a foreground
 * service alone. The SIP stack itself runs in Qt's thread of the same process.
 */
public class CallService extends Service
{
    static final String ACTION_HANGUP = "io.github.silentcasting.silentsoftphonefree.HANGUP";
    static final String ACTION_QUIT = "io.github.silentcasting.silentsoftphonefree.QUIT";

    private static CallService instance;

    // Without it the processor sleeps with the screen off, the keep-alive packets stop and
    // the router forgets the way back to the phone.
    private PowerManager.WakeLock wakeLock;
    private WifiManager.WifiLock wifiLock;

    /** Starts, updates or stops the service to match the state in Phone. */
    static void refresh(Context context)
    {
        if (!Phone.wantsService()) {
            stop(context);
        } else if (instance != null) {
            instance.update();
        } else {
            try {
                context.startForegroundService(new Intent(context, CallService.class));
            } catch (IllegalStateException e) {
                // Android 12 and later: not allowed while the app is in the background.
                Log.w(Phone.TAG, "the service can't start now", e);
            }
        }
    }

    static void stop(Context context)
    {
        context.stopService(new Intent(context, CallService.class));
    }

    @Override
    public void onCreate()
    {
        super.onCreate();
        instance = this;
        wakeLock = getSystemService(PowerManager.class)
                .newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "SilentSoftphone:registration");
        wakeLock.setReferenceCounted(false);
        final int wifiMode = Build.VERSION.SDK_INT >= 34 ? WifiManager.WIFI_MODE_FULL_LOW_LATENCY
                                                         : WifiManager.WIFI_MODE_FULL_HIGH_PERF;
        wifiLock = getApplicationContext().getSystemService(WifiManager.class)
                .createWifiLock(wifiMode, "SilentSoftphone:call");
        wifiLock.setReferenceCounted(false);
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId)
    {
        update();
        final String action = intent == null ? null : intent.getAction();
        if (ACTION_HANGUP.equals(action))
            Phone.hangup();
        else if (ACTION_QUIT.equals(action))
            Phone.quit();
        if (!Phone.wantsService() && !Phone.isQuitting())
            stopSelf();
        return START_NOT_STICKY; // without the Qt side there is nothing to keep running
    }

    @Override
    public void onDestroy()
    {
        instance = null;
        wakeLock.release();
        wifiLock.release();
        super.onDestroy();
    }

    @Override
    public IBinder onBind(Intent intent)
    {
        return null;
    }

    private void update()
    {
        final int call = Phone.callState();
        final boolean talking = call != Phone.NO_CALL && call != Phone.ALERTING;
        final Notification notification = talking ? Notifications.ongoingCall(this) : Notifications.registration(this);
        try {
            show(notification, types(talking));
        } catch (SecurityException | IllegalStateException e) {
            // The microphone can be claimed only while the app is on the screen, for example not
            // yet when a call is answered from the lock screen. Phone.setVisible() tries again.
            Log.w(Phone.TAG, "the service goes on without the microphone", e);
            show(notification, types(false));
        }

        wakeLock.acquire();
        if (talking)
            wifiLock.acquire();
        else
            wifiLock.release();
    }

    private void show(Notification notification, int types)
    {
        if (Build.VERSION.SDK_INT >= 29)
            startForeground(Notifications.SERVICE_ID, notification, types);
        else
            startForeground(Notifications.SERVICE_ID, notification);
    }

    // What the service is for, which Android 14 and later checks against the manifest.
    private int types(boolean talking)
    {
        if (Build.VERSION.SDK_INT < 29)
            return 0;
        int types = Build.VERSION.SDK_INT >= 34 && !talking ? ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE
                                                            : ServiceInfo.FOREGROUND_SERVICE_TYPE_PHONE_CALL;
        if (talking && Build.VERSION.SDK_INT >= 30
                && checkSelfPermission(Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED)
            types |= ServiceInfo.FOREGROUND_SERVICE_TYPE_MICROPHONE;
        return types;
    }
}
