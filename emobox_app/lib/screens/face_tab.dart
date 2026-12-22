import 'dart:math' as math;

import 'package:flutter/material.dart';
import 'package:flutter/services.dart';

import '../bot_link.dart';
import '../theme.dart';
import '../widgets/robot_face.dart';
import 'dashboard_tab.dart' show moodList;

const eyeColors = <int>[0x33E0FF, 0x46FF8C, 0xFFFFFF, 0xFFC83C, 0xFF5AA0, 0xB478FF, 0xFF4646, 0x3C8CFF];

/// hue 0-360 -> 0xRRGGBB (saturation 0.8, full brightness)
int hueToRgb(double h) {
  const s = 0.8;
  const c = s;
  final x = c * (1 - ((h / 60) % 2 - 1).abs());
  const m = 1 - c;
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

class FaceTab extends StatefulWidget {
  const FaceTab({super.key});
  @override
  State<FaceTab> createState() => _FaceTabState();
}

class _FaceTabState extends State<FaceTab> {
  final link = BotLink.instance;
  // local values while a finger is on a slider (so the UI never jumps back)
  int? color;
  double? size, bright, hue;
  String? mood;

  @override
  Widget build(BuildContext context) {
    return ListenableBuilder(
      listenable: link,
      builder: (context, _) {
        final robotCol = parseHex(link.cfg['col'] as String?, 0x33E0FF);
        final col = color ?? robotCol;
        final s = size ?? ((link.cfg['size'] as num?)?.toDouble() ?? 100);
        final b = bright ?? ((link.cfg['bright'] as num?)?.toDouble() ?? 85);
        final m = mood ?? (link.state['mood'] ?? 'neutral').toString();
        return ListView(
          padding: const EdgeInsets.fromLTRB(16, 4, 16, 24),
          children: [
            Center(child: RobotFace(mood: m, color: rgb(col), size: s, brightness: b, diameter: 180)),
            const SectionTitle('Mood'),
            GridView.count(
              crossAxisCount: 4,
              shrinkWrap: true,
              physics: const NeverScrollableScrollPhysics(),
              mainAxisSpacing: 10,
              crossAxisSpacing: 10,
              childAspectRatio: 1.05,
              children: [
                for (final e in moodList)
                  _Tile(
                    selected: m == e.$1,
                    onTap: () {
                      HapticFeedback.selectionClick();
                      setState(() => mood = e.$1);
                      link.mood(e.$1, ms: e.$1 == 'neutral' ? 0 : 15000).then((_) => mood = null);
                    },
                    child: Column(mainAxisAlignment: MainAxisAlignment.center, children: [
                      Text(e.$2, style: const TextStyle(fontSize: 26)),
                      const SizedBox(height: 4),
                      Text(e.$1 == 'neutral' ? 'calm' : e.$1, style: const TextStyle(fontSize: 11, color: Emo.muted)),
                    ]),
                  ),
              ],
            ),
            const SectionTitle('Eye colour'),
            GlowCard(
              child: Column(children: [
                Wrap(
                  spacing: 12,
                  runSpacing: 12,
                  alignment: WrapAlignment.center,
                  children: [
                    for (final c in eyeColors)
                      GestureDetector(
                        onTap: () {
                          HapticFeedback.selectionClick();
                          setState(() => color = c);
                          link.eyes(color: hexColor(c));
                        },
                        child: AnimatedContainer(
                          duration: const Duration(milliseconds: 180),
                          width: 42,
                          height: 42,
                          decoration: BoxDecoration(
                            color: rgb(c),
                            shape: BoxShape.circle,
                            border: Border.all(color: c == col ? Colors.white : Colors.transparent, width: 3),
                            boxShadow: c == col ? [BoxShadow(color: rgb(c).withValues(alpha: 0.6), blurRadius: 14)] : null,
                          ),
                        ),
                      ),
                  ],
                ),
                const SizedBox(height: 14),
                _HueSlider(
                  value: hue ?? HSVColor.fromColor(rgb(col)).hue,
                  onChanged: (v) {
                    final c = hueToRgb(v);
                    setState(() {
                      hue = v;
                      color = c;
                    });
                    link.sendLive('col', {'c': 'eyes', 'col': hexColor(c)});
                  },
                  onChangeEnd: (_) => hue = null,
                ),
              ]),
            ),
            const SectionTitle('Size & brightness'),
            GlowCard(
              child: Column(children: [
                _LabeledSlider(
                  icon: Icons.open_in_full,
                  label: 'Eye size',
                  value: s,
                  min: 60,
                  max: 130,
                  suffix: '%',
                  onChanged: (v) {
                    setState(() => size = v);
                    link.sendLive('size', {'c': 'eyes', 'size': v.round()});
                  },
                ),
                const SizedBox(height: 6),
                _LabeledSlider(
                  icon: Icons.light_mode_outlined,
                  label: 'Brightness',
                  value: b,
                  min: 10,
                  max: 100,
                  suffix: '%',
                  onChanged: (v) {
                    setState(() => bright = v);
                    link.sendLive('bright', {'c': 'eyes', 'bright': v.round()});
                  },
                ),
              ]),
            ),
            const SectionTitle('Make it look'),
            const _LookPad(),
          ],
        );
      },
    );
  }
}

class _Tile extends StatelessWidget {
  final bool selected;
  final VoidCallback onTap;
  final Widget child;
  const _Tile({required this.selected, required this.onTap, required this.child});
  @override
  Widget build(BuildContext context) {
    return GestureDetector(
      onTap: onTap,
      child: AnimatedContainer(
        duration: const Duration(milliseconds: 180),
        decoration: BoxDecoration(
          color: selected ? Emo.cyan.withValues(alpha: 0.16) : Emo.surface,
          borderRadius: BorderRadius.circular(18),
          border: Border.all(color: selected ? Emo.cyan : Emo.line),
        ),
        child: child,
      ),
    );
  }
}

class _LabeledSlider extends StatelessWidget {
  final IconData icon;
  final String label, suffix;
  final double value, min, max;
  final ValueChanged<double> onChanged;
  const _LabeledSlider({
    required this.icon,
    required this.label,
    required this.value,
    required this.min,
    required this.max,
    required this.onChanged,
    this.suffix = '',
  });
  @override
  Widget build(BuildContext context) {
    return Column(children: [
      Row(children: [
        Icon(icon, size: 18, color: Emo.muted),
        const SizedBox(width: 8),
        Text(label, style: const TextStyle(fontWeight: FontWeight.w600)),
        const Spacer(),
        Text('${value.round()}$suffix', style: const TextStyle(color: Emo.cyan, fontWeight: FontWeight.w800)),
      ]),
      Slider(value: value.clamp(min, max), min: min, max: max, onChanged: onChanged),
    ]);
  }
}

class _HueSlider extends StatelessWidget {
  final double value;
  final ValueChanged<double> onChanged;
  final ValueChanged<double> onChangeEnd;
  const _HueSlider({required this.value, required this.onChanged, required this.onChangeEnd});
  @override
  Widget build(BuildContext context) {
    return Stack(alignment: Alignment.center, children: [
      Container(
        height: 14,
        margin: const EdgeInsets.symmetric(horizontal: 24),
        decoration: BoxDecoration(
          borderRadius: BorderRadius.circular(7),
          gradient: LinearGradient(colors: [for (int h = 0; h <= 360; h += 30) rgb(hueToRgb(h.toDouble() % 360))]),
        ),
      ),
      SliderTheme(
        data: SliderTheme.of(context).copyWith(
          activeTrackColor: Colors.transparent,
          inactiveTrackColor: Colors.transparent,
          thumbColor: Colors.white,
        ),
        child: Slider(value: value.clamp(0, 359), max: 359, onChanged: onChanged, onChangeEnd: onChangeEnd),
      ),
    ]);
  }
}

/// Drag inside the pad to make the robot look around; let go to look ahead.
class _LookPad extends StatefulWidget {
  const _LookPad();
  @override
  State<_LookPad> createState() => _LookPadState();
}

class _LookPadState extends State<_LookPad> {
  Offset pos = Offset.zero; // -1..1

  void _send(Offset p) {
    setState(() => pos = p);
    BotLink.instance.sendLive('look', {
      'c': 'look',
      'x': double.parse(p.dx.toStringAsFixed(2)),
      'y': double.parse(p.dy.toStringAsFixed(2)),
    });
  }

  @override
  Widget build(BuildContext context) {
    return LayoutBuilder(builder: (context, c) {
      final side = math.min(c.maxWidth, 260.0);
      Offset norm(Offset local) => Offset(
            (local.dx / side * 2 - 1).clamp(-1.0, 1.0),
            (local.dy / side * 2 - 1).clamp(-1.0, 1.0),
          );
      return Center(
        child: GestureDetector(
          onPanStart: (d) => _send(norm(d.localPosition)),
          onPanUpdate: (d) => _send(norm(d.localPosition)),
          onPanEnd: (_) => _send(Offset.zero),
          onTapDown: (d) => _send(norm(d.localPosition)),
          child: Container(
            width: side,
            height: side,
            decoration: BoxDecoration(
              color: Emo.surface,
              shape: BoxShape.circle,
              border: Border.all(color: Emo.line),
            ),
            child: Stack(children: [
              const Center(child: Icon(Icons.add, color: Emo.line, size: 40)),
              Positioned(
                left: (pos.dx + 1) / 2 * side - 18,
                top: (pos.dy + 1) / 2 * side - 18,
                child: Container(
                  width: 36,
                  height: 36,
                  decoration: BoxDecoration(
                    color: Emo.cyan,
                    shape: BoxShape.circle,
                    boxShadow: [BoxShadow(color: Emo.cyan.withValues(alpha: 0.6), blurRadius: 16)],
                  ),
                ),
              ),
            ]),
          ),
        ),
      );
    });
  }
}
