import 'package:flutter/material.dart';
import 'package:flutter/services.dart';

import '../bot_link.dart';
import '../notif_forwarder.dart';
import '../theme.dart';
import '../updates.dart';
import 'alerts_page.dart';
import 'clock_section.dart';
import 'leg_check_page.dart';
import 'robot_update_section.dart';

const appVersion = '2.5.0';

class SettingsTab extends StatefulWidget {
  const SettingsTab({super.key});
  @override
  State<SettingsTab> createState() => _SettingsTabState();
}

class _SettingsTabState extends State<SettingsTab> with WidgetsBindingObserver {
  final link = BotLink.instance;
  final upd = AppUpdates.instance;

  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addObserver(this);
    upd.refresh();
    upd.watch(true);
  }

  @override
  void dispose() {
    upd.watch(false);
    WidgetsBinding.instance.removeObserver(this);
    super.dispose();
  }

  @override
  void didChangeAppLifecycleState(AppLifecycleState s) {
    if (s == AppLifecycleState.resumed) upd.refresh();   // back from the install-permission screen
  }
  List<double>? trims; // while calibrating
  bool trimDirty = false;

  static const sleepChoices = [0, 2, 5, 10, 20, 30, 60];
  static const servoNames = ['Left hip', 'Right hip', 'Left ankle', 'Right ankle'];

  Future<bool> _confirm(String title, String body, {String ok = 'OK', bool danger = false}) async {
    return await showDialog<bool>(
          context: context,
          builder: (c) => AlertDialog(
            backgroundColor: Emo.surface,
            title: Text(title),
            content: Text(body),
            actions: [
              TextButton(onPressed: () => Navigator.pop(c, false), child: const Text('Cancel')),
              FilledButton(
                style: danger ? FilledButton.styleFrom(backgroundColor: Emo.red, foregroundColor: Colors.white) : null,
                onPressed: () => Navigator.pop(c, true),
                child: Text(ok),
              ),
            ],
          ),
        ) ??
        false;
  }

  Future<void> _rename() async {
    final ctl = TextEditingController(text: link.robotName);
    final ok = await showDialog<bool>(
      context: context,
      builder: (dc) => AlertDialog(
        backgroundColor: Emo.surface,
        title: const Text('Robot name'),
        content: TextField(controller: ctl, maxLength: 20, autofocus: true),
        actions: [
          TextButton(onPressed: () => Navigator.pop(dc, false), child: const Text('Cancel')),
          FilledButton(onPressed: () => Navigator.pop(dc, true), child: const Text('Save')),
        ],
      ),
    );
    final n = ctl.text.replaceAll(RegExp(r'[^A-Za-z0-9 _-]'), '').trim();
    ctl.dispose();
    if (ok == true && n.isNotEmpty) {
      await link.setting({'name': n});
      if (mounted) {
        ScaffoldMessenger.of(context).showSnackBar(
            const SnackBar(content: Text('Saved. The new Bluetooth name appears after the robot restarts.')));
      }
    }
  }

  @override
  Widget build(BuildContext context) {
    return ListenableBuilder(
      listenable: Listenable.merge([link, NotifForwarder.instance, AppUpdates.instance]),
      builder: (context, _) {
        final c = link.cfg;
        final sleep = (c['sleep'] as num?)?.toInt() ?? 10;
        final robotTrim = ((c['trim'] as List?) ?? [0, 0, 0, 0]).map((e) => (e as num).toDouble()).toList();
        final tr = trims ?? robotTrim;
        final fw = NotifForwarder.instance;
        return ListView(
          padding: const EdgeInsets.fromLTRB(16, 0, 16, 28),
          children: [
            const SectionTitle('Robot'),
            _Group(children: [
              ListTile(
                leading: const Icon(Icons.badge_outlined),
                title: const Text('Name'),
                subtitle: Text(link.robotName, style: const TextStyle(color: Emo.muted)),
                trailing: const Icon(Icons.edit_outlined, size: 20),
                onTap: _rename,
              ),
              ListTile(
                leading: const Icon(Icons.notifications_outlined),
                title: const Text('Phone notifications'),
                subtitle: Text(
                    !fw.supported ? 'Android only' : (fw.enabled && fw.permissionGranted ? 'On' : 'Off'),
                    style: const TextStyle(color: Emo.muted)),
                trailing: const Icon(Icons.chevron_right),
                onTap: () => Navigator.of(context).push(MaterialPageRoute(builder: (_) => const AlertsPage())),
              ),
            ]),
            const SectionTitle('Behaviour'),
            _Group(children: [
              ListTile(
                leading: const Icon(Icons.bedtime_outlined),
                title: const Text('Sleep when nobody plays'),
                trailing: DropdownButton<int>(
                  value: sleepChoices.contains(sleep) ? sleep : 10,
                  underline: const SizedBox(),
                  dropdownColor: Emo.surface2,
                  items: [
                    for (final m in sleepChoices) DropdownMenuItem(value: m, child: Text(m == 0 ? 'Never' : 'after $m min')),
                  ],
                  onChanged: (v) => link.setting({'sleep': v}),
                ),
              ),
              SwitchListTile(
                secondary: const Icon(Icons.remove_red_eye_outlined),
                title: const Text('Lively eyes'),
                subtitle: const Text('Blinks, glances and little moods', style: TextStyle(color: Emo.muted)),
                value: c['idle'] as bool? ?? true,
                onChanged: (v) => link.setting({'idle': v}),
              ),
              SwitchListTile(
                secondary: const Icon(Icons.auto_awesome),
                title: const Text('Start-up logo'),
                subtitle: const Text('MechNerve animation when the robot switches on (robot 2.3+)',
                    style: TextStyle(color: Emo.muted)),
                value: c['boot'] as bool? ?? true,
                onChanged: c.containsKey('boot') ? (v) => link.setting({'boot': v}) : null,
              ),
              SwitchListTile(
                secondary: const Icon(Icons.directions_walk),
                title: const Text('Move by itself'),
                subtitle: const Text('Small wiggles now and then', style: TextStyle(color: Emo.muted)),
                value: c['auto'] as bool? ?? false,
                onChanged: (v) => link.setting({'auto': v}),
              ),
            ]),
            const SectionTitle('Clock'),
            const ClockSection(),
            SectionTitle('Leg calibration',
                trailing: trimDirty
                    ? const Text('not saved', style: TextStyle(color: Emo.amber, fontSize: 12, fontWeight: FontWeight.w700))
                    : null),
            GlowCard(
              glow: trimDirty ? Emo.amber : null,
              child: Column(children: [
                SizedBox(
                  width: double.infinity,
                  child: FilledButton.icon(
                    onPressed: () => Navigator.of(context).push(MaterialPageRoute(builder: (_) => const LegCheckPage())),
                    icon: Icon(link.legsOk ? Icons.verified : Icons.health_and_safety_outlined),
                    label: Text(link.legsOk ? 'Leg check passed - run again' : 'Run the leg check'),
                  ),
                ),
                const SizedBox(height: 12),
                const Text('If a leg is not straight when the robot stands, slide it until it is. '
                    'The leg moves gently while you slide.',
                    style: TextStyle(color: Emo.muted, fontSize: 13)),
                const SizedBox(height: 8),
                for (int i = 0; i < 4; i++)
                  Row(children: [
                    SizedBox(width: 92, child: Text(servoNames[i], style: const TextStyle(fontWeight: FontWeight.w600))),
                    Expanded(
                      child: Slider(
                        value: tr[i].clamp(-30, 30),
                        min: -30,
                        max: 30,
                        divisions: 60,
                        onChanged: (v) {
                          setState(() {
                            trims ??= List.of(robotTrim);
                            trims![i] = v;
                            trimDirty = true;
                          });
                          link.sendLive('trim$i', {'c': 'trim', 'i': i, 'v': v.round()});
                        },
                      ),
                    ),
                    SizedBox(
                      width: 44,
                      child: Text('${tr[i].round() >= 0 ? '+' : ''}${tr[i].round()}°',
                          textAlign: TextAlign.right, style: const TextStyle(color: Emo.cyan, fontWeight: FontWeight.w800)),
                    ),
                  ]),
                const SizedBox(height: 8),
                Row(children: [
                  Expanded(
                    child: OutlinedButton(
                      onPressed: !trimDirty
                          ? null
                          : () async {
                              for (int i = 0; i < 4; i++) {
                                await link.send({'c': 'trim', 'i': i, 'v': robotTrim[i].round()});
                              }
                              setState(() {
                                trims = null;
                                trimDirty = false;
                              });
                            },
                      child: const Text('Undo'),
                    ),
                  ),
                  const SizedBox(width: 12),
                  Expanded(
                    child: FilledButton(
                      onPressed: !trimDirty
                          ? null
                          : () async {
                              HapticFeedback.mediumImpact();
                              await link.send({'c': 'trim', 'i': -1, 'save': true});
                              setState(() {
                                trims = null;
                                trimDirty = false;
                              });
                            },
                      child: const Text('Save'),
                    ),
                  ),
                ]),
              ]),
            ),
            const SectionTitle('Robot software'),
            const RobotUpdateSection(),
            if (upd.supported) ...[
              const SectionTitle('App updates'),
              GlowCard(
                glow: upd.ready ? Emo.green : null,
                child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
                  SwitchListTile(
                    contentPadding: EdgeInsets.zero,
                    secondary: const Icon(Icons.system_update),
                    title: const Text('Update automatically'),
                    subtitle: const Text('Checks every hour and installs new versions by itself',
                        style: TextStyle(color: Emo.muted)),
                    value: upd.enabled,
                    onChanged: upd.setEnabled,
                  ),
                  Text(upd.status.isEmpty ? '–' : upd.status, style: const TextStyle(color: Emo.muted, fontSize: 13)),
                  if (upd.progress >= 0 && upd.progress < 100) ...[
                    const SizedBox(height: 8),
                    ClipRRect(
                      borderRadius: BorderRadius.circular(6),
                      child: LinearProgressIndicator(value: upd.progress / 100, minHeight: 6),
                    ),
                  ],
                  const SizedBox(height: 12),
                  if (!upd.canInstall) ...[
                    const Text('One time: allow EMOBOX to install its own updates.',
                        style: TextStyle(fontWeight: FontWeight.w600)),
                    const SizedBox(height: 8),
                    FilledButton.icon(
                      icon: const Icon(Icons.verified_user_outlined, size: 18),
                      label: const Text('Allow updates'),
                      onPressed: upd.allowInstalls,
                    ),
                    const SizedBox(height: 8),
                  ],
                  Row(children: [
                    Expanded(
                      child: OutlinedButton.icon(
                        icon: const Icon(Icons.refresh, size: 18),
                        label: const Text('Check now'),
                        onPressed: upd.checkNow,
                      ),
                    ),
                    if (upd.ready) ...[
                      const SizedBox(width: 12),
                      Expanded(
                        child: FilledButton.icon(
                          icon: const Icon(Icons.download_done, size: 18),
                          label: const Text('Install'),
                          onPressed: upd.installNow,
                        ),
                      ),
                    ],
                  ]),
                ]),
              ),
            ],
            const SectionTitle('About'),
            _Group(children: [
              _info(Icons.memory, 'Robot firmware', link.firmware.isEmpty ? '–' : link.firmware),
              _info(Icons.phone_android, 'App version', upd.build > 0 ? '$appVersion (build ${upd.build})' : appVersion),
              _info(Icons.bluetooth, 'Robot address', link.device?.remoteId.str ?? '–'),
              _info(Icons.timer_outlined, 'Robot on for', _uptime((link.state['up'] as num?)?.toInt())),
            ]),
            const SectionTitle('Connection'),
            Row(children: [
              Expanded(
                child: OutlinedButton.icon(
                  icon: const Icon(Icons.bluetooth_disabled, size: 18),
                  label: const Text('Disconnect'),
                  onPressed: link.disconnect,
                ),
              ),
              const SizedBox(width: 12),
              Expanded(
                child: OutlinedButton.icon(
                  icon: const Icon(Icons.restart_alt, size: 18),
                  label: const Text('Restart robot'),
                  onPressed: () => link.send({'c': 'restart'}),
                ),
              ),
            ]),
            const SectionTitle('Danger zone'),
            _Group(children: [
              ListTile(
                leading: const Icon(Icons.link_off, color: Emo.amber),
                title: const Text('Forget this robot'),
                subtitle: const Text('The app stops reconnecting to it', style: TextStyle(color: Emo.muted)),
                onTap: () async {
                  if (await _confirm('Forget robot?', 'You can connect again any time from the search screen.', ok: 'Forget')) {
                    await link.forget();
                  }
                },
              ),
              ListTile(
                leading: const Icon(Icons.delete_forever, color: Emo.red),
                title: const Text('Factory reset robot', style: TextStyle(color: Emo.red)),
                subtitle: const Text('Name, colours, behaviour and calibration go back to default',
                    style: TextStyle(color: Emo.muted)),
                onTap: () async {
                  if (await _confirm('Factory reset?', 'All robot settings and leg calibration will be erased.',
                      ok: 'Reset', danger: true)) {
                    await link.send({'c': 'factory'});
                  }
                },
              ),
            ]),
          ],
        );
      },
    );
  }

  Widget _info(IconData i, String t, String v) => ListTile(
        leading: Icon(i),
        title: Text(t),
        trailing: Text(v, style: const TextStyle(color: Emo.muted)),
      );

  String _uptime(int? s) {
    if (s == null) return '–';
    if (s < 60) return '$s s';
    if (s < 3600) return '${s ~/ 60} min';
    return '${s ~/ 3600} h ${(s % 3600) ~/ 60} min';
  }
}

class _Group extends StatelessWidget {
  final List<Widget> children;
  const _Group({required this.children});
  @override
  Widget build(BuildContext context) {
    return Container(
      decoration: BoxDecoration(
        color: Emo.surface,
        borderRadius: BorderRadius.circular(22),
        border: Border.all(color: Emo.line),
      ),
      clipBehavior: Clip.antiAlias,
      child: Column(children: [
        for (int i = 0; i < children.length; i++) ...[
          if (i > 0) const Divider(indent: 56),
          children[i],
        ],
      ]),
    );
  }
}
