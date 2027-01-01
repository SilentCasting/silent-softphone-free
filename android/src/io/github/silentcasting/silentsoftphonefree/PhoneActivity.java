// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

package io.github.silentcasting.silentsoftphonefree;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import android.os.Process;

import org.qtproject.qt.android.bindings.QtActivity;

/** The app's only window; Qt draws it. */
public class PhoneActivity extends QtActivity
{
    static final String ACTION_ANSWER = "io.github.silentcasting.silentsoftphonefree.ANSWER";
    static final int REQUEST_CERTIFICATE = 0x5510;
    static final int REQUEST_PERMISSIONS = 0x5511;

    @Override
    public void onCreate(Bundle savedInstanceState)
    {
        // QtActivity.onDestroy() ends with System.exit(), which destroys the C++ globals while
        // Android's drawing threads still use them, and the app would crash on its way out.
        Runtime.getRuntime().addShutdownHook(new Thread(() -> Process.killProcess(Process.myPid())));
        Phone.attach(this);
        Notifications.cancelStopped(this);
        super.onCreate(savedInstanceState);
    }

    @Override
    protected void onNewIntent(Intent intent)
    {
        super.onNewIntent(intent);
        if (ACTION_ANSWER.equals(intent.getAction()))
            Phone.answer();
    }

    @Override
    protected void onResume()
    {
        super.onResume();
        Phone.setVisible(true);
    }

    @Override
    protected void onPause()
    {
        super.onPause();
        Phone.setVisible(false);
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus)
    {
        super.onWindowFocusChanged(hasFocus);
        Phone.updateLocked(); // unlocking the phone under a call gives the focus back
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data)
    {
        if (requestCode != REQUEST_CERTIFICATE)
            super.onActivityResult(requestCode, resultCode, data);
        else if (resultCode == Activity.RESULT_OK && data != null && data.getData() != null)
            Phone.saveCertificate(data.getData());
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults)
    {
        if (requestCode == REQUEST_PERMISSIONS)
            Phone.permissionsAnswered();
        else
            super.onRequestPermissionsResult(requestCode, permissions, grantResults);
    }

    @Override
    protected void onDestroy()
    {
        // Qt can't go on without its window and ends the process here. That happens when the app
        // is swiped away from the recent apps, so say that calls won't ring any more.
        if (!Phone.isQuitting()) {
            if (Phone.wantsService())
                Notifications.showStopped(this);
            Phone.quit(); // super.onDestroy() waits until main() has returned
        }
        Phone.detach(this);
        super.onDestroy();
    }
}
