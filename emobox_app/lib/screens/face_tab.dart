import 'package:flutter/material.dart';

import '../bot_link.dart';

const moods = <(String, String, String)>[
  ('neutral', '😐', 'Calm'),
  ('happy', '😊', 'Happy'),
  ('excited', '🤩', 'Excited'),
  ('love', '😍', 'Love'),
  ('surprised', '😮', 'Surprised'),
  ('sad', '😢', 'Sad'),
  ('angry', '😠', 'Angry'),
  ('sleepy', '😴', 'Sleepy'),
];

const eyeColors = <int>[0x33E0FF, 0x46FF8C, 0xFFFFFF, 0xFFC83C, 0xFF5AA0, 0xB478FF, 0xFF4646, 0x3C8CFF];

Color rgb(int c) => Color(0xFF000000 | c);
String hex(int c) => '#${c.toRadixString(16).padLeft(6, '0').toUpperCase()}';
/// hue 0-360 -> 0xRRGGBB (saturation 0.8, full brightness)
int hueToRgb(double h) {
  const s = 0.8;
  final c = s, x = c * (1 - ((h / 60) % 2 - 1).abs()), m = 1 - c;
  final (r, g, b) = h < 60
      ? (c, x, 0.0)
      : h < 120
          ? (x, c, 0.0)
          : h < 180
              ? (0.0, c, x)
              : h < 240
                  ? (0.0, x, c)
                  : h < 300
                      ? (x, 0.0, c)
                      : (c, 0.0, x);
  int ch(double v) => ((v + m) * 255).round().clamp(0, 255);
  return (ch(r) << 16) | (ch(g) << 8) | ch(b);
}

int parseHex(String? s, int fallback) {
  if (s == null) return fallback;
  return int.tryParse(s.replaceFirst('#', ''), radix: 16) ?? fallback;
}

class FaceTab extends StatefulWidget {
  const FaceTab({super.key});
  @override
  State<FaceTab> createState() => _FaceTabState();
}

class _FaceTabState extends State<FaceTab> {
  final link = BotLink.instance;
  double? size, bright, hue;

  @override
  Widget build(BuildContext context) {
    return ListenableBuilder(
      listenable: link,
      builder: (context, _) {
        final current = link.state['mood'] as String? ?? 'neutral';
        final col = parseHex(link.cfg['col'] as String?, 0x33E0FF);
        final s = size ?? ((link.cfg['size'] as num?)?.toDouble() ?? 100);
        final b = bright ?? ((link.cfg['bright'] as num?)?.toDouble() ?? 85);
        return ListView(
          padding: const EdgeInsets.all(16),
          children: [
            _preview(col),
            const SizedBox(height: 16),
            Text('Mood', style: Theme.of(context).textTheme.titleMedium),
            const SizedBox(height: 8),
            Wrap(
              spacing: 8,
              runSpacing: 8,
              children: [
                for (final m in moods)
                  ChoiceChip(
                    label: Text('${m.$2}  ${m.$3}'),
                    selected: current == m.$1,
                    onSelected: (_) => link.mood(m.$1, ms: m.$1 == 'neutral' ? 0 : 15000),
                  ),
              ],
            ),
            const SizedBox(height: 20),
            Text('Eye colour', style: Theme.of(context).textTheme.titleMedium),
            const SizedBox(height: 8),
            Wrap(
              spacing: 10,
              runSpacing: 10,
              children: [
                for (final c in eyeColors)
                  GestureDetector(
                    onTap: () => link.eyes(color: hex(c)),
                    child: CircleAvatar(
                      radius: 20,
                      backgroundColor: rgb(c),
                      child: c == col ? const Icon(Icons.check, color: Colors.black) : null,
                    ),
                  ),
              ],
            ),
            const SizedBox(height: 8),
            Row(children: [
              const Text('Any colour'),
              Expanded(
                child: Slider(
                  value: hue ?? HSVColor.fromColor(rgb(col)).hue,
                  max: 359,
                  onChanged: (v) => setState(() => hue = v),
                  onChangeEnd: (v) {
                    link.eyes(color: hex(hueToRgb(v)));
                  },
                ),
              ),
            ]),
            const SizedBox(height: 12),
            Text('Eye size  ${s.round()}%', style: Theme.of(context).textTheme.titleMedium),
            Slider(
              value: s,
              min: 60,
              max: 130,
              divisions: 14,
              onChanged: (v) => setState(() => size = v),
              onChangeEnd: (v) => link.eyes(size: v.round()).then((_) => size = null),
            ),
            Text('Brightness  ${b.round()}%', style: Theme.of(context).textTheme.titleMedium),
            Slider(
              value: b,
              min: 10,
              max: 100,
              divisions: 18,
              onChanged: (v) => setState(() => bright = v),
              onChangeEnd: (v) => link.eyes(bright: v.round()).then((_) => bright = null),
            ),
            const SizedBox(height: 8),
            Text('Look', style: Theme.of(context).textTheme.titleMedium),
            const SizedBox(height: 8),
            _lookPad(),
          ],
        );
      },
    );
  }

  Widget _preview(int col) {
    return Center(
      child: Container(
        width: 150,
        height: 150,
        decoration: const BoxDecoration(color: Colors.black, shape: BoxShape.circle),
        child: Row(
          mainAxisAlignment: MainAxisAlignment.center,
          children: [
            for (int i = 0; i < 2; i++)
              Container(
                margin: const EdgeInsets.symmetric(horizontal: 7),
                width: 36,
                height: 46,
                decoration: BoxDecoration(color: rgb(col), borderRadius: BorderRadius.circular(13)),
              ),
          ],
        ),
      ),
    );
  }

  /// Drag inside the square to make the robot look around.
  Widget _lookPad() {
    return Center(
      child: Builder(builder: (context) {
        const side = 180.0;
        void send(Offset p) {
          final x = (p.dx / side * 2 - 1).clamp(-1.0, 1.0);
          final y = (p.dy / side * 2 - 1).clamp(-1.0, 1.0);
          link.send({'c': 'look', 'x': double.parse(x.toStringAsFixed(2)), 'y': double.parse(y.toStringAsFixed(2))});
        }

        return GestureDetector(
          onTapDown: (d) => send(d.localPosition),
          onPanEnd: (_) => link.send({'c': 'look', 'x': 0, 'y': 0}),
          onPanUpdate: (d) => send(d.localPosition),
          child: Container(
            width: side,
            height: side,
            decoration: BoxDecoration(
              borderRadius: BorderRadius.circular(16),
              border: Border.all(color: Theme.of(context).colorScheme.outline),
            ),
            child: const Center(child: Text('drag to look', style: TextStyle(color: Colors.grey))),
          ),
        );
      }),
    );
  }
}
