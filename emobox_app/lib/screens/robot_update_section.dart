import 'package:flutter/material.dart';

import '../bot_link.dart';
import '../robot_updates.dart';
import '../theme.dart';

/// Settings → Robot software: version, check, update.
class RobotUpdateSection extends StatefulWidget {
  const RobotUpdateSection({super.key});
  @override
  State<RobotUpdateSection> createState() => _RobotUpdateSectionState();
}

class _RobotUpdateSectionState extends State<RobotUpdateSection> {
  final ru = RobotUpdates.instance;
  final link = BotLink.instance;

  @override
  void initState() {
    super.initState();
    ru.check();
  }

  @override
  Widget build(BuildContext context) {
    return ListenableBuilder(
      listenable: Listenable.merge([ru, link]),
      builder: (context, _) {
        final fw = link.firmware.isEmpty ? '–' : link.firmware;
        final latest = ru.latestVersion ?? (ru.checking ? 'checking…' : '–');
        String note;
        if (!link.connected) {
          note = 'Connect to the robot to update it.';
        } else if (!link.hasOtaChannel) {
          note = 'This robot needs one update with the USB cable (to 2.2 or newer). After that, updates come from here.';
        } else if (link.otaSlot <= 0) {
          note = 'Flashed without update space: upload once by USB with Partition Scheme "Default 4MB with spiffs".';
        } else if (ru.available) {
          note = 'A newer robot software is ready. Takes about a minute.';
        } else if (ru.latestVersion != null) {
          note = 'The robot is up to date.';
        } else {
          note = ru.checkError ?? '';
        }
        return GlowCard(
          glow: ru.available && link.canUpdateOverBluetooth ? Emo.green : null,
          child: Column(crossAxisAlignment: CrossAxisAlignment.stretch, children: [
            Row(children: [
              const Icon(Icons.memory, color: Emo.cyan),
              const SizedBox(width: 12),
              Expanded(
                child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
                  Text('On the robot: $fw', style: const TextStyle(fontWeight: FontWeight.w700)),
                  Text('Latest: $latest', style: const TextStyle(color: Emo.muted, fontSize: 13)),
                ]),
              ),
            ]),
            if (note.isNotEmpty) ...[
              const SizedBox(height: 10),
              Text(note, style: const TextStyle(color: Emo.muted, fontSize: 13)),
            ],
            const SizedBox(height: 12),
            Row(children: [
              Expanded(
                child: OutlinedButton.icon(
                  icon: const Icon(Icons.refresh, size: 18),
                  label: const Text('Check'),
                  onPressed: ru.checking || ru.busy ? null : () => ru.check(force: true),
                ),
              ),
              const SizedBox(width: 12),
              Expanded(
                child: FilledButton.icon(
                  icon: const Icon(Icons.system_update_alt, size: 18),
                  label: Text(ru.available ? 'Update robot' : 'Reinstall'),
                  onPressed: link.canUpdateOverBluetooth && ru.latestVersion != null && !ru.busy
                      ? () => showRobotUpdate(context, reinstall: !ru.available)
                      : null,
                ),
              ),
            ]),
          ]),
        );
      },
    );
  }
}

/// Asks once, then shows the progress until the robot runs the new software.
Future<void> showRobotUpdate(BuildContext context, {bool reinstall = false}) async {
  final ru = RobotUpdates.instance;
  final v = ru.latestVersion ?? '';
  final go = await showDialog<bool>(
    context: context,
    builder: (c) => AlertDialog(
      backgroundColor: Emo.surface,
      title: Text(reinstall ? 'Reinstall robot software $v?' : 'Update robot to $v?'),
      content: const Text('Takes about a minute.\n\n'
          '• Keep the robot switched on\n'
          '• Keep the phone next to it\n'
          '• Keep this app open\n\n'
          'If anything goes wrong, the robot keeps its current software.'),
      actions: [
        TextButton(onPressed: () => Navigator.pop(c, false), child: const Text('Not now')),
        FilledButton(onPressed: () => Navigator.pop(c, true), child: const Text('Update')),
      ],
    ),
  );
  if (go != true || !context.mounted) return;
  ru.reset();
  ru.run();
  await showDialog<void>(
    context: context,
    barrierDismissible: false,
    builder: (c) => PopScope(
      canPop: false,
      child: ListenableBuilder(
        listenable: ru,
        builder: (c, _) {
          final done = ru.phase == RobotUpdatePhase.done;
          final failed = ru.phase == RobotUpdatePhase.failed;
          final color = done ? Emo.green : failed ? Emo.red : Emo.cyan;
          final steps = [
            (RobotUpdatePhase.downloading, 'Download'),
            (RobotUpdatePhase.checking, 'Check file'),
            (RobotUpdatePhase.sending, 'Send to robot'),
            (RobotUpdatePhase.restarting, 'Restart'),
          ];
          final idx = steps.indexWhere((s) => s.$1 == ru.phase);
          return AlertDialog(
            backgroundColor: Emo.surface,
            title: Row(children: [
              Icon(done ? Icons.check_circle : failed ? Icons.error_outline : Icons.system_update_alt, color: color),
              const SizedBox(width: 10),
              Expanded(child: Text(done ? 'Updated' : failed ? 'Update stopped' : 'Updating robot')),
            ]),
            content: Column(mainAxisSize: MainAxisSize.min, crossAxisAlignment: CrossAxisAlignment.stretch, children: [
              for (var i = 0; i < steps.length; i++)
                Padding(
                  padding: const EdgeInsets.symmetric(vertical: 3),
                  child: Row(children: [
                    Icon(
                      done || i < idx
                          ? Icons.check_circle
                          : i == idx
                              ? Icons.radio_button_checked
                              : Icons.radio_button_unchecked,
                      size: 18,
                      color: done || i < idx ? Emo.green : i == idx ? color : Emo.muted,
                    ),
                    const SizedBox(width: 10),
                    Text(steps[i].$2, style: TextStyle(color: i == idx ? Emo.text : Emo.muted)),
                  ]),
                ),
              const SizedBox(height: 14),
              if (!done && !failed)
                ClipRRect(
                  borderRadius: BorderRadius.circular(8),
                  child: LinearProgressIndicator(
                    value: ru.phase == RobotUpdatePhase.restarting || ru.phase == RobotUpdatePhase.checking
                        ? null
                        : ru.progress,
                    minHeight: 8,
                  ),
                ),
              const SizedBox(height: 12),
              Text(ru.message, style: TextStyle(color: failed ? Emo.red : Emo.muted, fontSize: 13)),
            ]),
            actions: [
              if (ru.phase == RobotUpdatePhase.sending)
                TextButton(onPressed: ru.cancel, child: const Text('Cancel')),
              if (done || failed)
                FilledButton(
                  onPressed: () {
                    ru.reset();
                    Navigator.pop(c);
                  },
                  child: const Text('OK'),
                ),
            ],
          );
        },
      ),
    ),
  );
}
