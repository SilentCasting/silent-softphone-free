// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

package io.github.silentcasting.silentsoftphonefree;

import android.content.Context;
import android.media.AudioAttributes;
import android.media.AudioManager;
import android.media.Ringtone;
import android.media.RingtoneManager;
import android.os.VibrationEffect;
import android.os.Vibrator;

/** Plays the phone's own ringtone and vibrates, as the ringer mode and Do Not Disturb allow. */
final class Ringer
{
    private static final long[] VIBRATION = { 0, 800, 1200 };

    private final AudioManager audioManager;
    private final Vibrator vibrator;
    private final Ringtone ringtone;
    private boolean enabled;

    Ringer(Context context)
    {
        audioManager = context.getSystemService(AudioManager.class);
        vibrator = context.getSystemService(Vibrator.class);
        ringtone = RingtoneManager.getRingtone(context,
                RingtoneManager.getDefaultUri(RingtoneManager.TYPE_RINGTONE));
        if (ringtone != null) {
            ringtone.setAudioAttributes(attributes());
            ringtone.setLooping(true);
        }
    }

    void start(boolean ring)
    {
        setEnabled(ring);
    }

    void setEnabled(boolean ring)
    {
        if (ring == enabled)
            return;
        if (!ring) {
            stop();
            return;
        }
        enabled = true;
        final int mode = audioManager.getRingerMode();
        if (ringtone != null && mode == AudioManager.RINGER_MODE_NORMAL)
            ringtone.play();
        if (mode != AudioManager.RINGER_MODE_SILENT)
            vibrator.vibrate(VibrationEffect.createWaveform(VIBRATION, 0), attributes());
    }

    void stop()
    {
        enabled = false;
        if (ringtone != null)
            ringtone.stop();
        vibrator.cancel();
    }

    private static AudioAttributes attributes()
    {
        return new AudioAttributes.Builder()
                .setUsage(AudioAttributes.USAGE_NOTIFICATION_RINGTONE)
                .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                .build();
    }
}
