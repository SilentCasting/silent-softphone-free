// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

package io.github.silentcasting.silentsoftphonefree;

import android.content.Context;
import android.media.AudioAttributes;
import android.media.AudioDeviceCallback;
import android.media.AudioDeviceInfo;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.os.Build;
import android.os.PowerManager;

import java.util.ArrayList;
import java.util.List;

/**
 * Android's sound settings for the length of a call: other apps go quiet, the call is heard in
 * the earpiece, the speaker or a headset, and the screen turns off at the ear.
 */
@SuppressWarnings("deprecation") // the calls for Android 11 and older
final class CallAudio
{
    private static final String EARPIECE = "earpiece";
    private static final String SPEAKER = "speaker";
    private static final String HEADSET = "headset";
    private static final String BLUETOOTH = "bluetooth";

    private final AudioManager audioManager;
    private final AudioFocusRequest focus;
    private final PowerManager.WakeLock proximity; // null if the phone has no sensor
    private final int previousMode;
    private String route = "";
    private List<String> routes = new ArrayList<>();

    private final AudioDeviceCallback devices = new AudioDeviceCallback() {
        @Override
        public void onAudioDevicesAdded(AudioDeviceInfo[] added) { devicesChanged(); }
        @Override
        public void onAudioDevicesRemoved(AudioDeviceInfo[] removed) { devicesChanged(); }
    };

    CallAudio(Context context)
    {
        audioManager = context.getSystemService(AudioManager.class);
        final PowerManager power = context.getSystemService(PowerManager.class);
        proximity = power.isWakeLockLevelSupported(PowerManager.PROXIMITY_SCREEN_OFF_WAKE_LOCK)
                ? power.newWakeLock(PowerManager.PROXIMITY_SCREEN_OFF_WAKE_LOCK, "SilentSoftphone:proximity")
                : null;
        if (proximity != null)
            proximity.setReferenceCounted(false);

        previousMode = audioManager.getMode();
        audioManager.setMode(AudioManager.MODE_IN_COMMUNICATION);
        focus = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN_TRANSIENT)
                .setAudioAttributes(new AudioAttributes.Builder()
                        .setUsage(AudioAttributes.USAGE_VOICE_COMMUNICATION)
                        .setContentType(AudioAttributes.CONTENT_TYPE_SPEECH)
                        .build())
                .build();
        audioManager.requestAudioFocus(focus);
        // Reports the devices connected now as well, so this also makes the first choice.
        audioManager.registerAudioDeviceCallback(devices, null);
    }

    void close()
    {
        audioManager.unregisterAudioDeviceCallback(devices);
        if (proximity != null)
            proximity.release();
        if (Build.VERSION.SDK_INT >= 31) {
            audioManager.clearCommunicationDevice();
        } else {
            stopBluetooth();
            audioManager.setSpeakerphoneOn(false);
        }
        audioManager.abandonAudioFocusRequest(focus);
        audioManager.setMode(previousMode);
        Phone.audioRoutesChanged("", "");
    }

    void select(String newRoute)
    {
        if (!routes.contains(newRoute))
            return;
        if (Build.VERSION.SDK_INT >= 31) {
            for (AudioDeviceInfo device : audioManager.getAvailableCommunicationDevices()) {
                if (routeOf(device).equals(newRoute) && audioManager.setCommunicationDevice(device))
                    break;
            }
        } else {
            if (newRoute.equals(BLUETOOTH)) {
                audioManager.startBluetoothSco();
                audioManager.setBluetoothScoOn(true);
            } else {
                stopBluetooth();
            }
            audioManager.setSpeakerphoneOn(newRoute.equals(SPEAKER));
        }
        route = newRoute;
        report();
    }

    // A headset that was just connected takes the call over, as in the phone's own dialer.
    private void devicesChanged()
    {
        final List<String> previous = routes;
        routes = availableRoutes();
        for (String better : new String[] { BLUETOOTH, HEADSET }) {
            if (routes.contains(better) && !previous.contains(better)) {
                select(better);
                return;
            }
        }
        if (!routes.contains(route))
            select(routes.contains(EARPIECE) ? EARPIECE : routes.isEmpty() ? "" : routes.get(0));
        else
            report();
    }

    private void report()
    {
        if (proximity != null) {
            if (route.equals(EARPIECE))
                proximity.acquire();
            else
                proximity.release(PowerManager.RELEASE_FLAG_WAIT_FOR_NO_PROXIMITY);
        }
        Phone.audioRoutesChanged(String.join(",", routes), route);
    }

    private void stopBluetooth()
    {
        audioManager.setBluetoothScoOn(false);
        audioManager.stopBluetoothSco();
    }

    private List<String> availableRoutes()
    {
        final List<AudioDeviceInfo> found = new ArrayList<>();
        if (Build.VERSION.SDK_INT >= 31) {
            found.addAll(audioManager.getAvailableCommunicationDevices());
        } else {
            for (AudioDeviceInfo device : audioManager.getDevices(AudioManager.GET_DEVICES_OUTPUTS))
                found.add(device);
        }
        final List<String> names = new ArrayList<>();
        for (String name : new String[] { EARPIECE, SPEAKER, HEADSET, BLUETOOTH }) {
            for (AudioDeviceInfo device : found) {
                if (routeOf(device).equals(name)) {
                    names.add(name);
                    break;
                }
            }
        }
        // With a wire in the socket Android plays through it instead of the earpiece.
        if (names.contains(HEADSET))
            names.remove(EARPIECE);
        return names;
    }

    private static String routeOf(AudioDeviceInfo device)
    {
        switch (device.getType()) {
        case AudioDeviceInfo.TYPE_BUILTIN_EARPIECE:
            return EARPIECE;
        case AudioDeviceInfo.TYPE_BUILTIN_SPEAKER:
            return SPEAKER;
        case AudioDeviceInfo.TYPE_WIRED_HEADSET:
        case AudioDeviceInfo.TYPE_WIRED_HEADPHONES:
        case AudioDeviceInfo.TYPE_USB_HEADSET:
            return HEADSET;
        case AudioDeviceInfo.TYPE_BLUETOOTH_SCO:
        case AudioDeviceInfo.TYPE_BLE_HEADSET:
        case AudioDeviceInfo.TYPE_HEARING_AID:
            return BLUETOOTH;
        default:
            return "";
        }
    }
}
