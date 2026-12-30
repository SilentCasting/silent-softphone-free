// SPDX-FileCopyrightText: 2026 Ihor Martseniuk and Silent Softphone Free contributors
// SPDX-License-Identifier: GPL-3.0-or-later

package io.github.silentcasting.silentsoftphonefree;

import android.content.Context;
import android.net.ConnectivityManager;
import android.net.LinkAddress;
import android.net.LinkProperties;
import android.net.Network;
import android.os.Handler;
import android.os.Looper;

import java.util.TreeSet;

/**
 * Tells when the phone gets another address: from Wi-Fi to mobile data and back, to another
 * Wi-Fi network, or with a VPN switched on or off.
 */
final class NetworkMonitor extends ConnectivityManager.NetworkCallback
{
    // The pieces of one change come separately, for example first IPv6 and then IPv4.
    private static final long SETTLE_MS = 1000;

    private final ConnectivityManager connectivity;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Runnable listener;
    private final Runnable check = this::compare;
    private String current;  // null until the first network is known
    private String latest;

    NetworkMonitor(Context context, Runnable listener)
    {
        this.listener = listener;
        connectivity = context.getSystemService(ConnectivityManager.class);
        connectivity.registerDefaultNetworkCallback(this, handler);
    }

    void close()
    {
        connectivity.unregisterNetworkCallback(this);
        handler.removeCallbacks(check);
    }

    @Override
    public void onLinkPropertiesChanged(Network network, LinkProperties properties)
    {
        final TreeSet<String> addresses = new TreeSet<>();
        for (LinkAddress address : properties.getLinkAddresses()) {
            if (!address.getAddress().isLinkLocalAddress())
                addresses.add(address.getAddress().getHostAddress());
        }
        if (addresses.isEmpty())
            return;
        latest = network + " " + addresses;
        handler.removeCallbacks(check);
        handler.postDelayed(check, SETTLE_MS);
    }

    @Override
    public void onLost(Network network)
    {
        // The same network can come back with the same address, but the PBX connection is gone.
        if (current != null)
            current = "";
        handler.removeCallbacks(check);
    }

    private void compare()
    {
        if (latest.equals(current))
            return;
        final boolean first = current == null;
        current = latest;
        if (!first)
            listener.run();
    }
}
