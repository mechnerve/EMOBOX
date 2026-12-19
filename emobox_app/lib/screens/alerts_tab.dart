import 'dart:async';

import 'package:flutter/material.dart';

import '../bot_link.dart';
import '../notif_forwarder.dart';

class AlertsTab extends StatefulWidget {
  const AlertsTab({super.key});
  @override
  State<AlertsTab> createState() => _AlertsTabState();
}

class _AlertsTabState extends State<AlertsTab> with WidgetsBindingObserver {
  final fw = NotifForwarder.instance;
  final link = BotLink.instance;
  double? nsec;
  String bgStatus = '...';
  Timer? _poll;

  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addObserver(this);
    fw.refreshPermission();
    _refreshBg();
    _poll = Timer.periodic(const Duration(seconds: 2), (_) => _refreshBg());
  }

  Future<void> _refreshBg() async {
    final s = await fw.backgroundStatus();
    if (mounted && s != bgStatus) setState(() => bgStatus = s);
  }

  @override
  void dispose() {
    _poll?.cancel();
    WidgetsBinding.instance.removeObserver(this);
    super.dispose();
  }

  // coming back from the phone's settings page: re-check the permission
  @override
  void didChangeAppLifecycleState(AppLifecycleState s) {
    if (s == AppLifecycleState.resumed) fw.refreshPermission();
  }

  @override
  Widget build(BuildContext context) {
    final t = Theme.of(context).textTheme;
    final cs = Theme.of(context).colorScheme;
    return ListenableBuilder(
      listenable: Listenable.merge([fw, link]),
      builder: (context, _) {
        final robotOn = link.cfg['notif'] as bool? ?? true;
        final secs = nsec ?? ((link.cfg['nsec'] as num?)?.toDouble() ?? 8);
        return ListView(
          padding: const EdgeInsets.all(16),
          children: [
            Text('On the robot', style: t.titleMedium),
            SwitchListTile(
              title: const Text('Show notifications on the face'),
              value: robotOn,
              onChanged: (v) => link.setting({'notif': v}),
            ),
            ListTile(
              title: Text('Show each one for ${secs.round()} s'),
              subtitle: Slider(
                value: secs.clamp(3, 30),
                min: 3,
                max: 30,
                divisions: 27,
                onChanged: (v) => setState(() => nsec = v),
                onChangeEnd: (v) => link.setting({'nsec': v.round()}).then((_) => nsec = null),
              ),
            ),
            OutlinedButton.icon(
              icon: const Icon(Icons.send),
              label: const Text('Send a test notification'),
              onPressed: () => fw.sendToRobot('EMOBOX', 'Hello!', 'This is how your messages will look on my face.', 'E'),
            ),
            const Divider(height: 32),
            Text('From this phone', style: t.titleMedium),
            const SizedBox(height: 8),
            if (!fw.supported)
              Card(
                child: Padding(
                  padding: const EdgeInsets.all(12),
                  child: Text(
                    'iPhone does not allow apps to read notifications from other apps, so forwarding '
                    'works only from an Android phone. Everything else in this app works on iPhone.',
                    style: t.bodyMedium,
                  ),
                ),
              )
            else ...[
              if (!fw.permissionGranted)
                Card(
                  color: cs.secondaryContainer,
                  child: Padding(
                    padding: const EdgeInsets.all(12),
                    child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
                      const Text('Step 1: allow EMOBOX to see notifications.'),
                      const SizedBox(height: 4),
                      Text('In the list that opens, find EMOBOX and switch it on.', style: t.bodySmall),
                      const SizedBox(height: 8),
                      FilledButton(onPressed: fw.openPermissionSettings, child: const Text('Open settings')),
                    ]),
                  ),
                ),
              SwitchListTile(
                title: const Text('Forward notifications to the robot'),
                subtitle: Text(fw.permissionGranted
                    ? 'Works even when this app is closed'
                    : 'Needs permission first'),
                value: fw.enabled && fw.permissionGranted,
                onChanged: fw.permissionGranted ? fw.setEnabled : null,
              ),
              if (fw.enabled && fw.permissionGranted && !fw.batteryUnrestricted)
                Card(
                  color: cs.secondaryContainer,
                  child: Padding(
                    padding: const EdgeInsets.all(12),
                    child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
                      const Text('Step 2: stop the phone from putting EMOBOX to sleep.'),
                      const SizedBox(height: 4),
                      Text('Choose "Allow" or "No restrictions". Without this, some phones stop '
                          'sending notifications after a while.', style: t.bodySmall),
                      const SizedBox(height: 8),
                      FilledButton(onPressed: fw.openBatterySettings, child: const Text('Battery settings')),
                    ]),
                  ),
                ),
              ListTile(
                leading: Icon(bgStatus == 'connected' ? Icons.link : Icons.link_off,
                    color: bgStatus == 'connected' ? Colors.green : null),
                title: const Text('Background link to robot'),
                subtitle: Text(bgStatus),
              ),
              Padding(
                padding: const EdgeInsets.symmetric(horizontal: 16),
                child: OutlinedButton.icon(
                  icon: const Icon(Icons.notifications_active_outlined),
                  label: const Text('Test the background path'),
                  onPressed: fw.enabled && fw.permissionGranted ? fw.testBackground : null,
                ),
              ),
              if (fw.lastForwarded.isNotEmpty)
                Padding(
                  padding: const EdgeInsets.symmetric(horizontal: 16),
                  child: Text('Last sent: ${fw.lastForwarded}', style: t.bodySmall),
                ),
              const SizedBox(height: 8),
              Text('Which apps', style: t.titleSmall),
              for (final a in knownApps)
                CheckboxListTile(
                  dense: true,
                  title: Text(a.label),
                  value: fw.allowed.contains(a.pkg),
                  onChanged: (v) => fw.setAllowed(a.pkg, v ?? false),
                ),
              CheckboxListTile(
                dense: true,
                title: const Text('All other apps'),
                value: fw.otherApps,
                onChanged: (v) => fw.setOtherApps(v ?? false),
              ),
            ],
          ],
        );
      },
    );
  }
}
