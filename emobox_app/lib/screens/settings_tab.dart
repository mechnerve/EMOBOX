import 'package:flutter/material.dart';

import '../bot_link.dart';

class SettingsTab extends StatefulWidget {
  const SettingsTab({super.key});
  @override
  State<SettingsTab> createState() => _SettingsTabState();
}

class _SettingsTabState extends State<SettingsTab> {
  final link = BotLink.instance;
  final nameCtl = TextEditingController();
  List<double>? trims; // while dragging
  bool trimDirty = false;

  static const sleepChoices = [0, 2, 5, 10, 20, 30, 60];
  static const servoNames = ['Left hip', 'Right hip', 'Left ankle', 'Right ankle'];

  @override
  void dispose() {
    nameCtl.dispose();
    super.dispose();
  }

  Future<bool> _confirm(String title, String body) async {
    return await showDialog<bool>(
          context: context,
          builder: (c) => AlertDialog(
            title: Text(title),
            content: Text(body),
            actions: [
              TextButton(onPressed: () => Navigator.pop(c, false), child: const Text('Cancel')),
              FilledButton(onPressed: () => Navigator.pop(c, true), child: const Text('OK')),
            ],
          ),
        ) ??
        false;
  }

  @override
  Widget build(BuildContext context) {
    final t = Theme.of(context).textTheme;
    return ListenableBuilder(
      listenable: link,
      builder: (context, _) {
        final c = link.cfg;
        final sleep = (c['sleep'] as num?)?.toInt() ?? 10;
        final speed = (c['speed'] as num?)?.toInt() ?? 2;
        final robotTrim = ((c['trim'] as List?) ?? [0, 0, 0, 0]).map((e) => (e as num).toDouble()).toList();
        final tr = trims ?? robotTrim;
        return ListView(
          padding: const EdgeInsets.all(16),
          children: [
            Text('Robot', style: t.titleMedium),
            ListTile(
              leading: const Icon(Icons.badge_outlined),
              title: const Text('Name'),
              subtitle: Text(link.robotName),
              trailing: const Icon(Icons.edit),
              onTap: () async {
                nameCtl.text = link.robotName;
                final ok = await showDialog<bool>(
                  context: context,
                  builder: (dc) => AlertDialog(
                    title: const Text('Robot name'),
                    content: TextField(controller: nameCtl, maxLength: 20, autofocus: true),
                    actions: [
                      TextButton(onPressed: () => Navigator.pop(dc, false), child: const Text('Cancel')),
                      FilledButton(onPressed: () => Navigator.pop(dc, true), child: const Text('Save')),
                    ],
                  ),
                );
                final n = nameCtl.text.replaceAll(RegExp(r'[^A-Za-z0-9 _-]'), '').trim();
                if (ok == true && n.isNotEmpty) {
                  await link.setting({'name': n});
                  if (mounted) {
                    ScaffoldMessenger.of(context).showSnackBar(
                        const SnackBar(content: Text('Saved. The new Bluetooth name shows after the robot restarts.')));
                  }
                }
              },
            ),
            const Divider(height: 24),
            Text('Power & behaviour', style: t.titleMedium),
            ListTile(
              leading: const Icon(Icons.bedtime_outlined),
              title: const Text('Go to sleep when nobody plays'),
              trailing: DropdownButton<int>(
                value: sleepChoices.contains(sleep) ? sleep : 10,
                items: [
                  for (final m in sleepChoices)
                    DropdownMenuItem(value: m, child: Text(m == 0 ? 'Never' : '$m min')),
                ],
                onChanged: (v) => link.setting({'sleep': v}),
              ),
            ),
            SwitchListTile(
              secondary: const Icon(Icons.remove_red_eye_outlined),
              title: const Text('Idle animations'),
              subtitle: const Text('Blinks and looks around'),
              value: c['idle'] as bool? ?? true,
              onChanged: (v) => link.setting({'idle': v}),
            ),
            SwitchListTile(
              secondary: const Icon(Icons.directions_walk),
              title: const Text('Move by itself'),
              subtitle: const Text('Little walks and dances now and then (uses more battery)'),
              value: c['auto'] as bool? ?? false,
              onChanged: (v) => link.setting({'auto': v}),
            ),
            ListTile(
              leading: const Icon(Icons.speed),
              title: const Text('Walking speed'),
              subtitle: SegmentedButton<int>(
                segments: const [
                  ButtonSegment(value: 1, label: Text('Slow')),
                  ButtonSegment(value: 2, label: Text('Normal')),
                  ButtonSegment(value: 3, label: Text('Fast')),
                ],
                selected: {speed},
                onSelectionChanged: (s) => link.setting({'speed': s.first}),
              ),
            ),
            const Divider(height: 24),
            Text('Servo calibration', style: t.titleMedium),
            Text('If a leg is not straight when standing, move its slider until it is, then Save.', style: t.bodySmall),
            for (int i = 0; i < 4; i++)
              ListTile(
                title: Text('${servoNames[i]}  ${tr[i].round() >= 0 ? '+' : ''}${tr[i].round()}°'),
                subtitle: Slider(
                  value: tr[i].clamp(-30, 30),
                  min: -30,
                  max: 30,
                  divisions: 60,
                  onChanged: (v) => setState(() {
                    trims ??= List.of(robotTrim);
                    trims![i] = v;
                    trimDirty = true;
                  }),
                  onChangeEnd: (v) => link.send({'c': 'trim', 'i': i, 'v': v.round()}),
                ),
              ),
            Row(mainAxisAlignment: MainAxisAlignment.end, children: [
              TextButton(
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
              const SizedBox(width: 8),
              FilledButton(
                onPressed: !trimDirty
                    ? null
                    : () async {
                        await link.send({'c': 'trim', 'i': -1, 'save': true});
                        setState(() {
                          trims = null;
                          trimDirty = false;
                        });
                      },
                child: const Text('Save calibration'),
              ),
            ]),
            const Divider(height: 24),
            Text('Info', style: t.titleMedium),
            ListTile(
              leading: const Icon(Icons.battery_std),
              title: Text('Battery ${link.state['bat'] ?? '-'}%'),
              subtitle: Text('${link.state['mv'] ?? '-'} mV'),
            ),
            ListTile(
              leading: const Icon(Icons.memory),
              title: Text('Firmware ${link.state['fw'] ?? '-'}'),
              subtitle: Text(link.device?.remoteId.str ?? ''),
            ),
            const Divider(height: 24),
            Wrap(spacing: 8, runSpacing: 8, children: [
              OutlinedButton.icon(
                icon: const Icon(Icons.bluetooth_disabled),
                label: const Text('Disconnect'),
                onPressed: link.disconnect,
              ),
              OutlinedButton.icon(
                icon: const Icon(Icons.link_off),
                label: const Text('Forget robot'),
                onPressed: link.forget,
              ),
              OutlinedButton.icon(
                icon: const Icon(Icons.restart_alt),
                label: const Text('Restart robot'),
                onPressed: () => link.send({'c': 'restart'}),
              ),
              OutlinedButton.icon(
                icon: const Icon(Icons.delete_forever),
                label: const Text('Factory reset'),
                onPressed: () async {
                  if (await _confirm('Factory reset?', 'All robot settings and calibration go back to default.')) {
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
}
