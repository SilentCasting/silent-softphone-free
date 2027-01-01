// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

package io.github.silentcasting.silentsoftphonefree;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Person;
import android.content.Context;
import android.content.Intent;
import android.graphics.drawable.Icon;
import android.os.Build;

import java.util.Arrays;

/** Everything the app shows in Android's notification area. */
final class Notifications
{
    static final int SERVICE_ID = 1;
    private static final int INCOMING_ID = 2;
    private static final int STOPPED_ID = 3;
    private static final int MISSED_ID = 4;

    private static final String CHANNEL_SERVICE = "service";
    private static final String CHANNEL_INCOMING = "incoming";
    private static final String CHANNEL_MISSED = "missed";

    private Notifications() {}

    static void createChannels(Context context)
    {
        final NotificationChannel service = new NotificationChannel(CHANNEL_SERVICE,
                context.getString(R.string.channel_service), NotificationManager.IMPORTANCE_LOW);
        service.setShowBadge(false);
        final NotificationChannel incoming = new NotificationChannel(CHANNEL_INCOMING,
                context.getString(R.string.channel_incoming), NotificationManager.IMPORTANCE_HIGH);
        // Ringer plays the ringtone and vibrates for as long as the call rings.
        incoming.setSound(null, null);
        incoming.enableVibration(false);
        incoming.setLockscreenVisibility(Notification.VISIBILITY_PUBLIC);
        final NotificationChannel missed = new NotificationChannel(CHANNEL_MISSED,
                context.getString(R.string.channel_missed), NotificationManager.IMPORTANCE_DEFAULT);
        manager(context).createNotificationChannels(Arrays.asList(service, incoming, missed));
    }

    static Notification registration(Context context)
    {
        final Notification.Builder builder = builder(context, CHANNEL_SERVICE)
                .setContentTitle(context.getString(Phone.isRegistered() ? R.string.ready_for_calls : R.string.not_connected))
                .setContentText(Phone.registrationText())
                .setCategory(Notification.CATEGORY_SERVICE)
                .setOngoing(true)
                .addAction(action(context, R.string.quit, serviceIntent(context, CallService.ACTION_QUIT)));
        return builder.build();
    }

    static Notification ongoingCall(Context context)
    {
        final boolean answered = Phone.answeredAt() > 0;
        final Notification.Builder builder = builder(context, CHANNEL_SERVICE)
                .setContentTitle(Phone.callerName())
                .setContentText(context.getString(!answered ? R.string.calling
                        : Phone.callState() == Phone.HELD ? R.string.call_on_hold : R.string.call_in_progress))
                .setCategory(Notification.CATEGORY_CALL)
                .setOngoing(true);
        if (answered)
            builder.setWhen(Phone.answeredAt()).setShowWhen(true).setUsesChronometer(true);
        final PendingIntent hangup = serviceIntent(context, CallService.ACTION_HANGUP);
        if (Build.VERSION.SDK_INT >= 31)
            builder.setStyle(Notification.CallStyle.forOngoingCall(caller(Phone.callerName()), hangup));
        else
            builder.addAction(action(context, R.string.hang_up, hangup));
        return builder.build();
    }

    static void showIncomingCall(Context context, String name, String number)
    {
        final PendingIntent open = openIntent(context, null);
        final PendingIntent answer = openIntent(context, PhoneActivity.ACTION_ANSWER);
        final PendingIntent decline = serviceIntent(context, CallService.ACTION_HANGUP);
        final Notification.Builder builder = builder(context, CHANNEL_INCOMING)
                .setContentTitle(name)
                .setContentText(name.equals(number) ? context.getString(R.string.incoming_call) : number)
                .setCategory(Notification.CATEGORY_CALL)
                .setVisibility(Notification.VISIBILITY_PUBLIC)
                .setOngoing(true)
                .setFullScreenIntent(open, true); // opens the app at once if the phone is locked
        if (Build.VERSION.SDK_INT >= 31) {
            builder.setStyle(Notification.CallStyle.forIncomingCall(caller(name), decline, answer));
        } else {
            builder.addAction(action(context, R.string.decline, decline));
            builder.addAction(action(context, R.string.answer, answer));
        }
        manager(context).notify(INCOMING_ID, builder.build());
    }

    static void cancelIncomingCall(Context context)
    {
        manager(context).cancel(INCOMING_ID);
    }

    static void showMissedCall(Context context, String caller)
    {
        manager(context).notify(MISSED_ID, builder(context, CHANNEL_MISSED)
                .setContentTitle(context.getString(R.string.missed_call))
                .setContentText(caller)
                .setCategory(Notification.CATEGORY_MISSED_CALL)
                .setShowWhen(true)
                .setAutoCancel(true)
                .build());
    }

    static void showStopped(Context context)
    {
        manager(context).notify(STOPPED_ID, builder(context, CHANNEL_MISSED)
                .setContentTitle(context.getString(R.string.stopped_title))
                .setContentText(context.getString(R.string.stopped_text))
                .setAutoCancel(true)
                .build());
    }

    static void cancelStopped(Context context)
    {
        manager(context).cancel(STOPPED_ID);
    }

    private static NotificationManager manager(Context context)
    {
        return context.getSystemService(NotificationManager.class);
    }

    private static Notification.Builder builder(Context context, String channel)
    {
        return new Notification.Builder(context, channel)
                .setSmallIcon(R.drawable.ic_notification)
                .setColor(context.getColor(R.color.accent))
                .setContentIntent(openIntent(context, null));
    }

    private static Person caller(String name)
    {
        return new Person.Builder().setName(name.isEmpty() ? "?" : name).setImportant(true).build();
    }

    private static Notification.Action action(Context context, int title, PendingIntent intent)
    {
        return new Notification.Action.Builder(Icon.createWithResource(context, R.drawable.ic_notification),
                context.getString(title), intent).build();
    }

    private static PendingIntent openIntent(Context context, String action)
    {
        final Intent intent = new Intent(context, PhoneActivity.class)
                .setAction(action == null ? Intent.ACTION_MAIN : action)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_SINGLE_TOP);
        return PendingIntent.getActivity(context, 0, intent,
                PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);
    }

    private static PendingIntent serviceIntent(Context context, String action)
    {
        final Intent intent = new Intent(context, CallService.class).setAction(action);
        return PendingIntent.getForegroundService(context, 0, intent,
                PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);
    }
}
