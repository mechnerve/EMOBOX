import 'package:flutter/material.dart';

import '../bot_link.dart';

const robotModes = <(String, IconData, String, String)>[
  ('pet', Icons.pets, 'Pet', 'Lives on your desk: blinks, looks around, reacts'),
  ('clock', Icons.schedule, 'Clock', 'Shows the time on its face'),
  ('dance', Icons.music_note, 'Dance', 'Plays a dance routine'),
  ('sleep', Icons.bedtime, 'Sleep', 'Closes its eyes and rests the motors'),
];

class ModesTab extends StatelessWidget {
  const ModesTab({super.key});

  @override
  Widget build(BuildContext context) {
    final link = BotLink.instance;
    final t = Theme.of(context).textTheme;
    return ListenableBuilder(
      listenable: link,
      builder: (context, _) {
        final current = link.state['mode'] as String? ?? 'pet';
        final moving = (link.state['move'] ?? 'none').toString();
        return ListView(
          padding: const EdgeInsets.all(16),
          children: [
            Text('Mode', style: t.titleMedium),
            const SizedBox(height: 8),
            for (final m in robotModes)
              Card(
                color: current == m.$1 ? Theme.of(context).colorScheme.primaryContainer : null,
                child: ListTile(
                  leading: Icon(m.$2),
                  title: Text(m.$3),
                  subtitle: Text(m.$4),
                  trailing: current == m.$1 ? const Icon(Icons.check_circle) : null,
                  onTap: () => link.mode(m.$1),
                ),
              ),
            const SizedBox(height: 20),
            Row(children: [
              Text('Move', style: t.titleMedium),
              const Spacer(),
              if (moving != 'none' && moving != 'null') Chip(label: Text('moving: $moving')),
            ]),
            const SizedBox(height: 8),
            Center(
              child: SizedBox(
                width: 240,
                child: Column(children: [
                  _btn(Icons.arrow_upward, 'Forward', () => link.move('fwd')),
                  Row(mainAxisAlignment: MainAxisAlignment.spaceBetween, children: [
                    _btn(Icons.rotate_left, 'Left', () => link.move('left')),
                    IconButton.filledTonal(
                      iconSize: 36,
                      onPressed: () => link.move('stop'),
                      icon: const Icon(Icons.stop),
                      tooltip: 'Stop',
                    ),
                    _btn(Icons.rotate_right, 'Right', () => link.move('right')),
                  ]),
                  _btn(Icons.arrow_downward, 'Back', () => link.move('back')),
                ]),
              ),
            ),
            const SizedBox(height: 16),
            Text('Tricks', style: t.titleMedium),
            const SizedBox(height: 8),
            Wrap(spacing: 8, runSpacing: 8, children: [
              ActionChip(avatar: const Icon(Icons.waves), label: const Text('Swing'), onPressed: () => link.move('swing')),
              ActionChip(avatar: const Icon(Icons.height), label: const Text('Tiptoe'), onPressed: () => link.move('tiptoe')),
              ActionChip(avatar: const Icon(Icons.vibration), label: const Text('Shake'), onPressed: () => link.move('shake')),
              ActionChip(avatar: const Icon(Icons.celebration), label: const Text('Dance'), onPressed: () => link.move('dance')),
            ]),
            const SizedBox(height: 12),
            Text('Tip: walking speed is in Settings.', style: t.bodySmall),
          ],
        );
      },
    );
  }

  Widget _btn(IconData i, String tip, VoidCallback f) =>
      IconButton.filled(iconSize: 36, onPressed: f, icon: Icon(i), tooltip: tip);
}
