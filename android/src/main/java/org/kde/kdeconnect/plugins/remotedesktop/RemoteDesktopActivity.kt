/*
 * SPDX-FileCopyrightText: 2026 KDE Connect Developers
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */
package org.kde.kdeconnect.plugins.remotedesktop

import org.kde.kdeconnect.plugins.remotedesktop.headset.HeadsetFailure
import org.kde.kdeconnect.plugins.remotedesktop.headset.HeadsetActivity
import org.kde.kdeconnect.plugins.remotedesktop.headset.HeadsetLink
import org.kde.kdeconnect.plugins.remotedesktop.headset.HeadsetLinkConfirmation
import org.kde.kdeconnect.plugins.remotedesktop.headset.PanelDescriptor
import android.app.Activity
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.ResultReceiver
import android.provider.Settings
import android.view.View
import android.widget.AdapterView
import android.widget.ArrayAdapter
import android.widget.Toast
import androidx.activity.OnBackPressedCallback
import androidx.activity.result.contract.ActivityResultContracts
import com.freerdp.freerdpcore.presentation.SessionActivity
import org.kde.kdeconnect.KdeConnect
import org.kde.kdeconnect.Device
import org.kde.kdeconnect.base.BaseActivity
import org.kde.kdeconnect.extensions.viewBinding
import org.kde.kdeconnect.plugins.remotedesktop.RemoteDesktopPlugin.Companion.EXTRA_DEVICE_ID
import org.kde.kdeconnect.plugins.hotspot.HotspotNegotiation
import org.kde.kdeconnect.plugins.hotspot.HotspotPlugin
import org.kde.kdeconnect_tp.R
import org.kde.kdeconnect_tp.databinding.ActivityRemoteDesktopBinding
import com.google.android.material.snackbar.Snackbar
import java.net.InetAddress
import java.net.InetSocketAddress
import java.net.Socket

internal fun buildFreeRdpUri(connection: RemoteDesktopPlugin.ConnectionInfo): Uri {
    val rawHost = connection.host.hostAddress.orEmpty()
    val uriHost = if (rawHost.contains(':')) "[${rawHost.replace("%", "%25")}]" else rawHost
    val authority = "${Uri.encode(connection.username)}@$uriHost:${connection.port}"
    val certificatePolicy = if (connection.certificateFingerprint.isEmpty()) {
        "tofu"
    } else {
        // AutoDeny prevents a mismatch from falling back to an interactive
        // certificate callback or a previously selected accept-all policy.
        "deny,fingerprint:sha256:${connection.certificateFingerprint}"
    }
    return Uri.Builder()
        .scheme("freerdp")
        .encodedAuthority(authority)
        .appendPath("connect")
        .appendQueryParameter("p", connection.password)
        .appendQueryParameter("cert", certificatePolicy)
        .appendQueryParameter("sec", connection.securityMode)
        // KRdp implements the RDP graphics pipeline with AVC420. Advertising
        // the unrelated progressive codec makes FreeRDP initialize an extra
        // path which KRdp neither needs nor negotiates.
        .appendQueryParameter("gfx", "AVC420")
        .appendQueryParameter("network", "lan")
        .appendQueryParameter("clipboard", "-")
        .appendQueryParameter("audio-mode", "2")
        .apply {
            connection.panel?.let {
                appendQueryParameter("size", "${it.getInt("width")}x${it.getInt("height")}")
            }
        }
        .build()
}

class RemoteDesktopActivity : BaseActivity<ActivityRemoteDesktopBinding>(), RemoteDesktopPlugin.Listener {
    override val binding: ActivityRemoteDesktopBinding by viewBinding(ActivityRemoteDesktopBinding::inflate)

    private var deviceId: String? = null
    private var launchedSessionId: String? = null
    private var observedDevice: Device? = null
    private var observedPlugin: RemoteDesktopPlugin? = null
    private var started = false
    /** The link the computer negotiated for this cast (row 1016): its address there, where the stream goes; the
     * sentence the screen shows while the link is made */
    private var linkHost: InetAddress? = null
    private var linkNote: String? = null
    @Volatile private var linkWait: Thread? = null
    private var savingChannel = 0
    private var linkSnackbar: Snackbar? = null
    private val pluginsChangedListener = Device.PluginsChangedListener {
        runOnUiThread { if (started) observePlugin() }
    }

    private val connectionStateReceiver = object : ResultReceiver(Handler(Looper.getMainLooper())) {
        override fun onReceiveResult(resultCode: Int, resultData: Bundle?) {
            val sessionId = launchedSessionId ?: return
            when (resultCode) {
                SessionActivity.CONNECTION_STATE_CONNECTED -> plugin()?.markClientConnected(sessionId)
				SessionActivity.CONNECTION_STATE_DISCONNECTED -> plugin()?.markClientDisconnected(sessionId)
                SessionActivity.CONNECTION_STATE_INPUT_DIAGNOSTIC -> {
                    resultData
                        ?.getString(SessionActivity.EXTRA_CONNECTION_STATE_DETAIL)
                        ?.trim()
                        ?.takeIf(String::isNotEmpty)
                        ?.let { plugin()?.recordClientDiagnostic(it) }
                }
                SessionActivity.CONNECTION_STATE_FAILED -> {
                    val detail = resultData
                        ?.getString(SessionActivity.EXTRA_CONNECTION_STATE_DETAIL)
                        ?.trim()
                        ?.takeIf(String::isNotEmpty)
                    val failureMessage = detail?.let {
                        getString(R.string.remote_desktop_connection_failed_details, it)
                    } ?: getString(R.string.remote_desktop_connection_failed)
                    // Stop the PC session immediately. A following disconnect must not
                    // erase the reason while the headset still displays it.
                    plugin()?.markClientConnectionFailed(sessionId, failureMessage)
                }
            }
        }
    }

    private val rdpSessionLauncher = registerForActivityResult(ActivityResultContracts.StartActivityForResult()) { result ->
        val sessionId = launchedSessionId
        launchedSessionId = null
        if (sessionId != null) {
            val currentDeviceId = deviceId
            if (currentDeviceId != null) {
                KdeConnect.getInstance().clearRemoteDesktopSession(currentDeviceId, sessionId)
            }
            if (result.resultCode == Activity.RESULT_CANCELED) {
                val nativeError = result.data
                    ?.getStringExtra(SessionActivity.EXTRA_CONNECTION_ERROR)
                    ?.trim()
                    ?.takeIf(String::isNotEmpty)
                val failureMessage = nativeError?.let {
                    getString(R.string.remote_desktop_connection_failed_details, it)
                } ?: getString(R.string.remote_desktop_connection_failed)
                plugin()?.markClientConnectionFailed(sessionId, failureMessage)
            } else {
                plugin()?.markClientFinished(sessionId)
            }
        }
        endLink()
        updateState()
        HeadsetFailure.offer(this, result.data)
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        deviceId = intent.getStringExtra(EXTRA_DEVICE_ID)
        launchedSessionId = savedInstanceState?.getString(STATE_LAUNCHED_SESSION_ID)
        if (deviceId == null) {
            finish()
            return
        }

        setSupportActionBar(binding.toolbarLayout.toolbar)
        supportActionBar?.setDisplayHomeAsUpEnabled(true)
        supportActionBar?.setDisplayShowHomeEnabled(true)
        supportActionBar?.title = getString(R.string.open_remote_desktop)

        binding.modeSpinner.adapter = ArrayAdapter(
            this,
            android.R.layout.simple_spinner_dropdown_item,
            listOf(
                getString(R.string.remote_desktop_mode_monitor),
                getString(R.string.remote_desktop_mode_workspace),
                getString(R.string.remote_desktop_mode_virtual_monitor),
                getString(R.string.remote_desktop_mode_headset),
                getString(R.string.remote_desktop_mode_headset_no_lenses)
            )
        )
        binding.modeSpinner.setSelection(0)
        binding.modeSpinner.onItemSelectedListener = object : AdapterView.OnItemSelectedListener {
            override fun onItemSelected(parent: AdapterView<*>?, view: View?, position: Int, id: Long) = updateState()
            override fun onNothingSelected(parent: AdapterView<*>?) = Unit
        }

        binding.qualitySlider.addOnChangeListener { _, value, _ ->
            binding.qualityValue.text = getString(R.string.remote_desktop_quality_value, value.toInt())
        }
        binding.qualitySlider.value = DEFAULT_QUALITY.toFloat()

        binding.buttonStart.setOnClickListener { startCast() }
        binding.buttonStop.setOnClickListener { plugin()?.stopSession() }
        binding.buttonCopyDiagnostics.setOnClickListener { copyDiagnostics() }
        binding.buttonClearDiagnostics.setOnClickListener { plugin()?.clearDiagnosticLog() }
        binding.buttonSendDiagnostics.setOnClickListener { plugin()?.sendDiagnosticsToDesktop() }
        onBackPressedDispatcher.addCallback(this, object : OnBackPressedCallback(true) {
            override fun handleOnBackPressed() {
                if (launchedSessionId == null) {
                    plugin()?.stopSession()
                }
                finish()
            }
        })
        updateState()
    }

    override fun onSaveInstanceState(outState: Bundle) {
        super.onSaveInstanceState(outState)
        launchedSessionId?.let { outState.putString(STATE_LAUNCHED_SESSION_ID, it) }
    }

    override fun onStart() {
        super.onStart()
        started = true
        observedDevice = deviceId?.let { KdeConnect.getInstance().getDevice(it) }
        observedDevice?.addPluginsChangedListener(pluginsChangedListener)
        observePlugin()
    }

    private fun observePlugin() {
        val current = plugin()
        if (observedPlugin !== current) {
            observedPlugin?.removeListener(this)
            observedPlugin = current
            current?.addListener(this)
            current?.requestCapabilities()
        }
        consumeConnection()
        updateState()
    }

    override fun onStop() {
        started = false
        linkWait = null
        observedDevice?.removePluginsChangedListener(pluginsChangedListener)
        observedDevice = null
        observedPlugin?.removeListener(this)
        observedPlugin = null
        super.onStop()
    }

    override fun onSupportNavigateUp(): Boolean {
        onBackPressedDispatcher.onBackPressed()
        return true
    }

    override fun onRemoteDesktopStateChanged() {
        runOnUiThread {
            consumeConnection()
            updateState()
        }
    }

    private fun hotspotPlugin(): HotspotPlugin? =
        KdeConnect.getInstance().getDevicePlugin(deviceId, HotspotPlugin::class.java)

    /** A headset cast asks the computer for its link first (the network both are on, its hotspot or the cable); other
     * modes, and a computer without the hotspot plugin, start at once on the link KDE Connect has */
    private fun startCast() {
        val hotspot = hotspotPlugin()
        if (binding.modeSpinner.selectedItemPosition < 3 || hotspot == null) {
            requestSession()
            return
        }
        linkHost = null
        showLink(getString(R.string.hotspot_asking))
        hotspot.requestLink({ action, text -> onLink(action, text) }, this)
    }

    private fun onLink(action: HotspotNegotiation.Action, text: String) {
        showLink(text)
        when (action) {
            HotspotNegotiation.Action.StayShared -> requestSession()
            is HotspotNegotiation.Action.Save -> { savingChannel = action.channel; reachThenStream(action.address) }
            is HotspotNegotiation.Action.Suggest -> reachThenStream(action.address)
            is HotspotNegotiation.Action.JoinNow -> reachThenStream(action.address)
            is HotspotNegotiation.Action.AddLegacy -> reachThenStream(action.address)
            is HotspotNegotiation.Action.Cable -> offerTetheringSettings(text)
            is HotspotNegotiation.Action.CableUp -> reachThenStream(action.address)
            else -> Unit
        }
    }

    /** Android 11 and later: the person refused Android's save sheet (or Android could not save the network): said at
     * once, with what to do, instead of waiting 90 s for a join that cannot come */
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode != HotspotNegotiation.ADD_NETWORKS_REQUEST || android.os.Build.VERSION.SDK_INT < 30) return
        val results = data?.getIntegerArrayListExtra(Settings.EXTRA_WIFI_NETWORK_RESULT_LIST)
        if (HotspotNegotiation.saveTaken(resultCode == Activity.RESULT_OK, results)) return
        linkWait = null
        showLink(getString(R.string.hotspot_add_refused, savingChannel, getString(R.string.remote_desktop_start)))
    }

    /** The stream starts once the computer answers at its address on the new link (the phone has joined it) */
    private fun reachThenStream(address: String) {
        if (address.isEmpty()) {
            showLink(getString(R.string.hotspot_join_then_start, getString(R.string.remote_desktop_start)))
            return
        }
        val waiter = Thread {
            val until = System.currentTimeMillis() + LINK_WAIT_MS
            var host: InetAddress? = null
            while (host == null && System.currentTimeMillis() < until && linkWait === Thread.currentThread()) {
                host = try {
                    Socket().use { it.connect(InetSocketAddress(address, KDE_CONNECT_PORT), 1000) }
                    InetAddress.getByName(address)
                } catch (_: Exception) {
                    Thread.sleep(1000)
                    null
                }
            }
            // The stream is asked over KDE Connect's own link, which comes back on the new network a moment after the
            // computer answers there: asked before, the request would find no computer and the stream would never start
            while (host != null && plugin() == null && System.currentTimeMillis() < until && linkWait === Thread.currentThread()) {
                Thread.sleep(500)
            }
            if (linkWait !== Thread.currentThread()) return@Thread
            runOnUiThread {
                if (host != null && plugin() != null) {
                    linkHost = host
                    linkSnackbar?.dismiss()
                    requestSession()
                } else {
                    showLink(getString(R.string.hotspot_join_timeout, getString(R.string.remote_desktop_start)))
                }
            }
        }
        linkWait = waiter
        waiter.start()
    }

    /** No public setting opens USB tethering itself: the network settings, where it is, with the sentence saying so */
    private fun offerTetheringSettings(text: String) {
        val intent = Intent(Settings.ACTION_WIRELESS_SETTINGS)
        linkSnackbar = Snackbar.make(binding.root, text, Snackbar.LENGTH_INDEFINITE).apply {
            if (intent.resolveActivity(packageManager) != null) {
                setAction(R.string.hotspot_network_settings) { startActivity(intent) }
            }
            show()
        }
    }

    private fun showLink(text: String) {
        linkNote = text
        updateState()
    }

    /** The end of the casting: the computer is told (its hotspot stops), the negotiated link is forgotten */
    private fun endLink() {
        linkWait = null
        linkSnackbar?.dismiss()
        linkSnackbar = null
        if (linkNote != null || linkHost != null) hotspotPlugin()?.stopLink()
        linkHost = null
        linkNote = null
    }

    private fun requestSession() {
        val plugin = plugin() ?: return
        val metrics = resources.displayMetrics
        val mode = when (binding.modeSpinner.selectedItemPosition) {
            1 -> RemoteDesktopPlugin.SessionMode.WORKSPACE
            2, 3, 4 -> RemoteDesktopPlugin.SessionMode.VIRTUAL_MONITOR
            else -> RemoteDesktopPlugin.SessionMode.MONITOR
        }
        val monitor = plugin.monitors.getOrNull(binding.monitorSpinner.selectedItemPosition)
        plugin.requestSession(
            mode = mode,
            monitorIndex = monitor?.index ?: 0,
            width = metrics.widthPixels,
            height = metrics.heightPixels,
            scale = metrics.density.toDouble(),
            quality = binding.qualitySlider.value.toInt(),
            panel = if (binding.modeSpinner.selectedItemPosition >= 3) {
                PanelDescriptor.measure(this, binding.modeSpinner.selectedItemPosition == 4)
            } else null
        )
    }

    private fun consumeConnection() {
        if (launchedSessionId != null) {
            return
        }
        val plugin = plugin() ?: return
        val connection = plugin.consumePendingConnection() ?: return
        val currentDeviceId = deviceId ?: return
        if (!KdeConnect.getInstance().registerRemoteDesktopSession(currentDeviceId, connection.sessionId)) {
            plugin.markClientConnectionFailed(connection.sessionId, getString(R.string.remote_desktop_session_busy))
            return
        }
        launchedSessionId = connection.sessionId
        plugin.markClientStarted(connection.sessionId)

        val uri = buildFreeRdpUri(linkHost?.let { connection.copy(host = it) } ?: connection)
        val activity = if (connection.panel != null) HeadsetActivity::class.java else SessionActivity::class.java
        val intent = Intent(this, activity).apply {
            if (connection.panel != null) putExtra(HeadsetActivity.EXTRA_COMPUTER, "paired-$currentDeviceId")
            putExtra(HeadsetLink.EXTRA, HeadsetLinkConfirmation.shownOverKdeConnect(connection.panel))
            putExtra(HeadsetActivity.EXTRA_NO_LENSES, connection.panel?.optString("lensProfile") in listOf("none", "shinecon-fit-d"))
            action = Intent.ACTION_VIEW
            data = uri
            putExtra(SessionActivity.EXTRA_CONNECTION_STATE_RECEIVER, connectionStateReceiver)
            putExtra(SessionActivity.EXTRA_INPUT_MODE, SessionActivity.INPUT_MODE_KDE_TOUCHPAD)
        }
        try {
            rdpSessionLauncher.launch(intent)
        } catch (exception: RuntimeException) {
            launchedSessionId = null
            KdeConnect.getInstance().clearRemoteDesktopSession(currentDeviceId, connection.sessionId)
            plugin.markClientConnectionFailed(
                connection.sessionId,
                exception.localizedMessage ?: getString(R.string.remote_desktop_client_failed)
            )
        }
    }

    private fun updateState() {
        val plugin = plugin()
        if (plugin == null) {
            // While the phone changes network for a headset cast, KDE Connect's link is down for a moment: the cast's own
            // sentence says what is happening (and, after 90 s, that the computer was not reached), not "not available"
            binding.statusText.text = linkNote ?: getString(R.string.remote_desktop_unavailable)
            binding.buttonStart.isEnabled = false
            binding.buttonStop.isEnabled = false
            return
        }

        val monitorLabels = plugin.monitors.map { monitor ->
            val primary = if (monitor.primary) getString(R.string.remote_desktop_primary_monitor_suffix) else ""
            "${monitor.name} (${monitor.width}×${monitor.height})$primary"
        }
        val previousSelection = binding.monitorSpinner.selectedItemPosition.coerceAtLeast(0)
        binding.monitorSpinner.adapter = ArrayAdapter(
            this,
            android.R.layout.simple_spinner_dropdown_item,
            monitorLabels.ifEmpty { listOf(getString(R.string.remote_desktop_no_monitors)) }
        )
        binding.monitorSpinner.setSelection(previousSelection.coerceAtMost(binding.monitorSpinner.count - 1))

        binding.statusText.text = when (plugin.status) {
            RemoteDesktopPlugin.STATUS_REQUESTING -> getString(R.string.remote_desktop_status_requesting)
            RemoteDesktopPlugin.STATUS_AWAITING_PERMISSION -> getString(R.string.remote_desktop_status_awaiting_permission)
            RemoteDesktopPlugin.STATUS_STARTING -> getString(R.string.remote_desktop_status_starting)
            RemoteDesktopPlugin.STATUS_READY -> getString(R.string.remote_desktop_status_ready)
            RemoteDesktopPlugin.STATUS_CONNECTING -> getString(R.string.remote_desktop_status_connecting)
            RemoteDesktopPlugin.STATUS_CONNECTED -> getString(R.string.remote_desktop_status_connected)
            RemoteDesktopPlugin.STATUS_STOPPING -> getString(R.string.remote_desktop_status_stopping)
            RemoteDesktopPlugin.STATUS_FAILED -> plugin.message ?: getString(R.string.remote_desktop_client_failed)
            else -> if (plugin.remoteDesktopAvailable) {
                getString(R.string.remote_desktop_status_available)
            } else {
                plugin.remoteDesktopUnavailableReason ?: getString(R.string.remote_desktop_unavailable)
            }
        }

        // while the link for a headset cast is made, its sentence is the status
        if (plugin.currentSessionId == null && linkNote != null) binding.statusText.text = linkNote

        val busy = plugin.currentSessionId != null && plugin.status !in setOf(
            RemoteDesktopPlugin.STATUS_IDLE,
            RemoteDesktopPlugin.STATUS_STOPPED,
            RemoteDesktopPlugin.STATUS_FAILED
        )
        binding.buttonStart.isEnabled = plugin.remoteDesktopAvailable && !busy && launchedSessionId == null
        binding.buttonStop.isEnabled = busy || launchedSessionId != null
        binding.monitorLabel.visibility = if (binding.modeSpinner.selectedItemPosition == 0) View.VISIBLE else View.GONE
        binding.monitorSpinner.visibility = binding.monitorLabel.visibility
        binding.diagnosticsText.text = plugin.diagnosticLog().ifEmpty {
            getString(R.string.remote_desktop_diagnostics_empty)
        }
        binding.buttonCopyDiagnostics.isEnabled = plugin.diagnosticLog().isNotEmpty()
        binding.buttonSendDiagnostics.isEnabled = plugin.diagnosticLog().isNotEmpty()
    }

    private fun copyDiagnostics() {
        val diagnostics = plugin()?.diagnosticLog().orEmpty()
        if (diagnostics.isEmpty()) {
            return
        }
        val clipboard = getSystemService(ClipboardManager::class.java)
        clipboard.setPrimaryClip(ClipData.newPlainText(getString(R.string.remote_desktop_diagnostics), diagnostics))
        Toast.makeText(this, R.string.remote_desktop_diagnostics_copied, Toast.LENGTH_SHORT).show()
    }

    private fun plugin(): RemoteDesktopPlugin? =
        KdeConnect.getInstance().getDevicePlugin(deviceId, RemoteDesktopPlugin::class.java)

    companion object {
        private const val DEFAULT_QUALITY = 70
        private const val KDE_CONNECT_PORT = 1716
        private const val LINK_WAIT_MS = 90_000L
        private const val STATE_LAUNCHED_SESSION_ID = "launchedSessionId"
    }
}
