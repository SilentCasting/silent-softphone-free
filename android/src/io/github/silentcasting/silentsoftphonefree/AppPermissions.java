// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

package io.github.silentcasting.silentsoftphonefree;

import android.Manifest;
import android.annotation.SuppressLint;
import android.app.Activity;
import android.app.NotificationManager;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.PowerManager;
import android.provider.Settings;

import java.util.ArrayList;
import java.util.List;

/** The permissions behind Settings → Permissions; the names are those of Permissions.h. */
final class AppPermissions
{
    private static final String GRANTED = "granted";
    private static final String DENIED = "denied";
    private static final String UNDETERMINED = "undetermined";

    private AppPermissions() {}

    static String status(Context context, Activity activity, String name)
    {
        switch (name) {
        case "battery":
            return context.getSystemService(PowerManager.class)
                    .isIgnoringBatteryOptimizations(context.getPackageName()) ? GRANTED : UNDETERMINED;
        case "lockScreen":
            return Build.VERSION.SDK_INT < 34
                    || context.getSystemService(NotificationManager.class).canUseFullScreenIntent() ? GRANTED : DENIED;
        default:
            break;
        }
        final String permission = androidName(name);
        if (permission == null) // Android 12 and older has no question, only a switch in the settings
            return context.getSystemService(NotificationManager.class).areNotificationsEnabled() ? GRANTED : DENIED;
        if (context.checkSelfPermission(permission) == PackageManager.PERMISSION_GRANTED)
            return GRANTED;
        // Android doesn't tell "not asked yet" from "refused for good", so remember the question.
        final boolean canAsk = !asked(context).getBoolean(permission, false)
                || (activity != null && activity.shouldShowRequestPermissionRationale(permission));
        return canAsk ? UNDETERMINED : DENIED;
    }

    /** "microphone", "notifications", or "missing" for all that were not asked for yet. */
    static void request(Activity activity, String name)
    {
        final List<String> wanted = new ArrayList<>();
        for (String each : new String[] { "microphone", "notifications" }) {
            final String permission = androidName(each);
            if (permission == null || activity.checkSelfPermission(permission) == PackageManager.PERMISSION_GRANTED)
                continue;
            if (name.equals(each) || (name.equals("missing") && !asked(activity).getBoolean(permission, false)))
                wanted.add(permission);
        }
        if (wanted.isEmpty())
            return;
        final SharedPreferences.Editor remember = asked(activity).edit();
        for (String permission : wanted)
            remember.putBoolean(permission, true);
        remember.apply();
        activity.requestPermissions(wanted.toArray(new String[0]), PhoneActivity.REQUEST_PERMISSIONS);
    }

    @SuppressLint("BatteryLife") // calls must ring at any time, which is what the exception is for
    static void openSettings(Context context, String name)
    {
        final Uri app = Uri.fromParts("package", context.getPackageName(), null);
        final Intent intent;
        if (name.equals("battery"))
            intent = new Intent(Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS, app);
        else if (name.equals("lockScreen") && Build.VERSION.SDK_INT >= 34)
            intent = new Intent(Settings.ACTION_MANAGE_APP_USE_FULL_SCREEN_INTENT, app);
        else if (name.equals("notifications"))
            intent = new Intent(Settings.ACTION_APP_NOTIFICATION_SETTINGS)
                    .putExtra(Settings.EXTRA_APP_PACKAGE, context.getPackageName());
        else
            intent = new Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, app);
        Phone.openScreen(intent);
    }

    private static String androidName(String name)
    {
        if (name.equals("microphone"))
            return Manifest.permission.RECORD_AUDIO;
        return Build.VERSION.SDK_INT >= 33 ? Manifest.permission.POST_NOTIFICATIONS : null;
    }

    private static SharedPreferences asked(Context context)
    {
        return context.getSharedPreferences("asked-permissions", Context.MODE_PRIVATE);
    }
}
