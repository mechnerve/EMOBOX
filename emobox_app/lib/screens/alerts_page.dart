import 'dart:async';

import 'package:flutter/material.dart';
import 'package:shared_preferences/shared_preferences.dart';

import '../bot_link.dart';
import '../notif_forwarder.dart';
import '../theme.dart';

/// Phone notifications on the robot's face (Android only).
class AlertsPage extends StatefulWidget {
  const AlertsPage({super.key});
  @override
  State<AlertsPage> createState() => _AlertsPageState();
}

class _AlertsPageState extends State<AlertsPage> with WidgetsBindingObserver {
  final fw = NotifForwarder.instance;
  final link = BotLink.instance;
  double? nsec;
  String bgStatus = '…';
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

  /// Google asks apps to explain clearly, before asking, why they need to read notifications.
  Future<void> _askAccess() async {
    final prefs = await SharedPreferences.getInstance();
    if (!(prefs.getBool('notif_disclosure_ok') ?? false)) {
      if (!mounted) return;
      final ok = await showModalBottomSheet<bool>(
        context: context,
        backgroundColor: Emo.surface,
        isScrollControlled: true,
        shape: const RoundedRectangleBorder(borderRadius: BorderRadius.vertical(top: Radius.circular(26))),
        builder: (c) => const _Disclosure(),
      );
      if (ok != true) return;
      await prefs.setBool('notif_disclosure_ok', true);
    }
    await fw.openPermissionSettings();
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(title: const Text('NOTIFICATIONS')),
      body: ListenableBuilder(
        listenable: Listenable.merge([fw, link]),
        builder: (context, _) {
          final robotOn = link.cfg['notif'] as bool? ?? true;
          final secs = nsec ?? ((link.cfg['nsec'] as num?)?.toDouble() ?? 8);
          final ready = fw.supported && fw.permissionGranted;
          final bgOk = bgStatus == 'connected';
          return ListView(
            padding: const EdgeInsets.fromLTRB(16, 0, 16, 28),
            children: [
              if (!fw.supported)
                const GlowCard(
                  child: Text(
                    'iPhone does not let apps read notifications from other apps, so this only works with an '
                    'Android phone. Everything else in EMOBOX works on iPhone.',
                  ),
                )
              else ...[
                const SectionTitle('Setup'),
                _Step(
                  n: 1,
                  done: fw.permissionGranted,
                  title: 'Allow notification access',
                  body: 'Android will ask you to switch EMOBOX on. If the switch is greyed out: '
                      'App info → ⋮ → Allow restricted settings, then try again.',
                  action: fw.permissionGranted ? null : ('Allow', _askAccess),
                ),
                _Step(
                  n: 2,
                  done: fw.enabled,
                  title: 'Turn forwarding on',
                  body: 'Works even when this app is closed.',
                  trailing: Switch(value: fw.enabled && ready, onChanged: ready ? fw.setEnabled : null),
                ),
                _Step(
                  n: 3,
                  done: fw.batteryUnrestricted,
                  title: 'Let it run in the background',
                  body: 'Choose "Allow" so the phone does not stop it. On Xiaomi, Realme, Oppo or Vivo also switch on Autostart.',
                  action: fw.batteryUnrestricted ? null : ('Open', fw.openBatterySettings),
                ),
                const SectionTitle('Status'),
                GlowCard(
                  glow: fw.enabled && ready ? (bgOk ? Emo.green : Emo.amber) : null,
                  child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
                    Row(children: [
                      Icon(bgOk ? Icons.link : Icons.link_off, color: bgOk ? Emo.green : Emo.amber),
                      const SizedBox(width: 10),
                      Expanded(child: Text('Background link: $bgStatus', style: const TextStyle(fontWeight: FontWeight.w600))),
                    ]),
                    if (fw.lastForwarded.isNotEmpty) ...[
                      const SizedBox(height: 8),
                      Text('Last sent: ${fw.lastForwarded}', style: const TextStyle(color: Emo.muted, fontSize: 13)),
                    ],
                    const SizedBox(height: 12),
                    OutlinedButton.icon(
                      icon: const Icon(Icons.send, size: 18),
                      label: const Text('Send a test notification'),
                      onPressed: fw.enabled && ready ? fw.testBackground : null,
                    ),
                  ]),
                ),
                const SectionTitle('Which apps'),
                Container(
                  decoration: BoxDecoration(
                    color: Emo.surface,
                    borderRadius: BorderRadius.circular(22),
                    border: Border.all(color: Emo.line),
                  ),
                  child: Column(children: [
                    for (final a in knownApps)
                      CheckboxListTile(
                        dense: true,
                        activeColor: Emo.cyan,
                        checkColor: Colors.black,
                        title: Text(a.label),
                        value: fw.allowed.contains(a.pkg),
                        onChanged: (v) => fw.setAllowed(a.pkg, v ?? false),
                      ),
                    CheckboxListTile(
                      dense: true,
                      activeColor: Emo.cyan,
                      checkColor: Colors.black,
                      title: const Text('All other apps'),
                      value: fw.otherApps,
                      onChanged: (v) => fw.setOtherApps(v ?? false),
                    ),
                  ]),
                ),
              ],
              const SectionTitle('On the robot'),
              GlowCard(
                child: Column(children: [
                  SwitchListTile(
                    contentPadding: EdgeInsets.zero,
                    title: const Text('Show notifications on the face'),
                    value: robotOn,
                    onChanged: (v) => link.setting({'notif': v}),
                  ),
                  Row(children: [
                    const Text('Show each for'),
                    Expanded(
                      child: Slider(
                        value: secs.clamp(3, 30),
                        min: 3,
                        max: 30,
                        divisions: 27,
                        onChanged: (v) => setState(() => nsec = v),
                        onChangeEnd: (v) => link.setting({'nsec': v.round()}).then((_) => nsec = null),
                      ),
                    ),
                    Text('${secs.round()} s', style: const TextStyle(color: Emo.cyan, fontWeight: FontWeight.w800)),
                  ]),
                ]),
              ),
              const SizedBox(height: 18),
              const Text(
                'Privacy: notification text goes only from your phone to your robot over Bluetooth. '
                'Nothing is stored or sent to the internet.',
                textAlign: TextAlign.center,
                style: TextStyle(color: Emo.muted, fontSize: 12),
              ),
            ],
          );
        },
      ),
    );
  }
}

class _Step extends StatelessWidget {
  final int n;
  final bool done;
  final String title, body;
  final (String, Future<void> Function())? action;
  final Widget? trailing;
  const _Step({required this.n, required this.done, required this.title, required this.body, this.action, this.trailing});

  @override
  Widget build(BuildContext context) {
    return Padding(
      padding: const EdgeInsets.only(bottom: 10),
      child: GlowCard(
        glow: done ? Emo.green : null,
        child: Row(children: [
          CircleAvatar(
            radius: 16,
            backgroundColor: done ? Emo.green : Emo.surface2,
            child: done
                ? const Icon(Icons.check, size: 18, color: Colors.black)
                : Text('$n', style: const TextStyle(fontWeight: FontWeight.w800, color: Emo.text)),
          ),
          const SizedBox(width: 14),
          Expanded(
            child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
              Text(title, style: const TextStyle(fontWeight: FontWeight.w700)),
              const SizedBox(height: 3),
              Text(body, style: const TextStyle(color: Emo.muted, fontSize: 12.5)),
            ]),
          ),
          if (trailing != null) trailing!,
          if (action != null) ...[
            const SizedBox(width: 8),
            FilledButton(
              style: FilledButton.styleFrom(padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 10)),
              onPressed: () => action!.$2(),
              child: Text(action!.$1),
            ),
          ],
        ]),
      ),
    );
  }
}

class _Disclosure extends StatelessWidget {
  const _Disclosure();
  @override
  Widget build(BuildContext context) {
    return SafeArea(
      child: Padding(
        padding: const EdgeInsets.fromLTRB(24, 20, 24, 20),
        child: Column(mainAxisSize: MainAxisSize.min, crossAxisAlignment: CrossAxisAlignment.start, children: [
          const Icon(Icons.privacy_tip_outlined, color: Emo.cyan, size: 36),
          const SizedBox(height: 12),
          const Text('Before you allow access', style: TextStyle(fontSize: 22, fontWeight: FontWeight.w800)),
          const SizedBox(height: 12),
          const Text(
            'EMOBOX will read the notifications from the apps you choose (for example WhatsApp) so it can '
            'show the sender and message on your robot\'s screen.',
          ),
          const SizedBox(height: 10),
          const _Point(icon: Icons.bluetooth, text: 'Sent only to your own robot, over Bluetooth.'),
          const _Point(icon: Icons.cloud_off, text: 'Never uploaded, shared or stored.'),
          const _Point(icon: Icons.toggle_off_outlined, text: 'You can turn it off here at any time.'),
          const SizedBox(height: 20),
          Row(children: [
            Expanded(child: OutlinedButton(onPressed: () => Navigator.pop(context, false), child: const Text('Not now'))),
            const SizedBox(width: 12),
            Expanded(child: FilledButton(onPressed: () => Navigator.pop(context, true), child: const Text('Continue'))),
          ]),
        ]),
      ),
    );
  }
}

class _Point extends StatelessWidget {
  final IconData icon;
  final String text;
  const _Point({required this.icon, required this.text});
  @override
  Widget build(BuildContext context) => Padding(
        padding: const EdgeInsets.only(top: 8),
        child: Row(children: [
          Icon(icon, color: Emo.green, size: 20),
          const SizedBox(width: 10),
          Expanded(child: Text(text)),
        ]),
      );
}
