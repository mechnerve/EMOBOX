import 'dart:async';

import 'package:flutter/material.dart';
import 'package:flutter/services.dart';

import '../bot_link.dart';
import '../theme.dart';
import 'leg_check_page.dart';

/// Walking pad (hold to walk, let go to stop), tricks and speed.
class MoveTab extends StatelessWidget {
  const MoveTab({super.key});

  @override
  Widget build(BuildContext context) {
    final link = BotLink.instance;
    return ListenableBuilder(
      listenable: link,
      builder: (context, _) {
        final speed = (link.cfg['speed'] as num?)?.toInt() ?? 2;
        final walking = link.state['move'] == true;
        return ListView(
          padding: const EdgeInsets.fromLTRB(16, 4, 16, 24),
          children: [
            if (link.hasLegCheck && !link.legsOk) ...[
              const SizedBox(height: 8),
              GlowCard(
                glow: Emo.amber,
                child: Row(children: [
                  const Icon(Icons.health_and_safety_outlined, color: Emo.amber),
                  const SizedBox(width: 12),
                  const Expanded(
                    child: Text('Walking and dancing are locked until the leg check passes, so the robot '
                        'doesn\'t fall.', style: TextStyle(height: 1.35)),
                  ),
                  const SizedBox(width: 8),
                  FilledButton(
                    onPressed: () => Navigator.of(context).push(MaterialPageRoute(builder: (_) => const LegCheckPage())),
                    child: const Text('Check'),
                  ),
                ]),
              ),
            ],
            const SectionTitle('Walk'),
            GlowCard(
              glow: walking ? Emo.cyan : null,
              padding: const EdgeInsets.symmetric(vertical: 22),
              child: Column(children: [
                const _HoldButton(icon: Icons.keyboard_arrow_up_rounded, move: 'fwd', label: 'Forward'),
                const SizedBox(height: 10),
                Row(mainAxisAlignment: MainAxisAlignment.center, children: [
                  const _HoldButton(icon: Icons.rotate_left_rounded, move: 'left', label: 'Turn left'),
                  const SizedBox(width: 10),
                  _StopButton(onTap: () {
                    HapticFeedback.mediumImpact();
                    link.move('stop');
                  }),
                  const SizedBox(width: 10),
                  const _HoldButton(icon: Icons.rotate_right_rounded, move: 'right', label: 'Turn right'),
                ]),
                const SizedBox(height: 10),
                const _HoldButton(icon: Icons.keyboard_arrow_down_rounded, move: 'back', label: 'Back'),
                const SizedBox(height: 14),
                Text(walking ? 'Walking…' : 'Hold an arrow to walk, let go to stop',
                    style: const TextStyle(color: Emo.muted, fontSize: 13)),
              ]),
            ),
            const SectionTitle('Tricks'),
            GridView.count(
              crossAxisCount: 4,
              shrinkWrap: true,
              physics: const NeverScrollableScrollPhysics(),
              mainAxisSpacing: 10,
              crossAxisSpacing: 10,
              children: const [
                _Trick(icon: Icons.waves, label: 'Swing', move: 'swing'),
                _Trick(icon: Icons.height, label: 'Tiptoe', move: 'tiptoe'),
                _Trick(icon: Icons.vibration, label: 'Shake', move: 'shake'),
                _Trick(icon: Icons.celebration, label: 'Dance', move: 'dance'),
              ],
            ),
            const SectionTitle('Speed'),
            SegmentedButton<int>(
              style: SegmentedButton.styleFrom(
                selectedBackgroundColor: Emo.cyan.withValues(alpha: 0.2),
                selectedForegroundColor: Emo.cyan,
                side: const BorderSide(color: Emo.line),
                padding: const EdgeInsets.symmetric(vertical: 14),
              ),
              segments: const [
                ButtonSegment(value: 1, label: Text('Slow'), icon: Icon(Icons.slow_motion_video)),
                ButtonSegment(value: 2, label: Text('Normal'), icon: Icon(Icons.directions_walk)),
                ButtonSegment(value: 3, label: Text('Fast'), icon: Icon(Icons.directions_run)),
              ],
              selected: {speed},
              onSelectionChanged: (s) {
                HapticFeedback.selectionClick();
                link.setting({'speed': s.first});
              },
            ),
            const SizedBox(height: 18),
            const Text(
              'Legs move smoothly and stop gently. If a leg isn\'t straight when standing, '
              'fix it in Settings → Leg calibration.',
              textAlign: TextAlign.center,
              style: TextStyle(color: Emo.muted, fontSize: 12),
            ),
          ],
        );
      },
    );
  }
}

/// Starts walking on press, stops on release.
class _HoldButton extends StatefulWidget {
  final IconData icon;
  final String move, label;
  const _HoldButton({required this.icon, required this.move, required this.label});
  @override
  State<_HoldButton> createState() => _HoldButtonState();
}

class _HoldButtonState extends State<_HoldButton> {
  bool down = false;
  Timer? _keepAlive;

  // While the finger is down the app repeats "keep walking" every 1.5 s.
  // If the robot stops hearing it (phone out of range, app closed) it stops by itself.
  void _send() => BotLink.instance.send({'c': 'move', 'v': widget.move, 'n': 30, 'hold': true});

  void _start() {
    setState(() => down = true);
    HapticFeedback.lightImpact();
    _send();
    _keepAlive?.cancel();
    _keepAlive = Timer.periodic(const Duration(milliseconds: 1500), (_) => _send());
  }

  void _end() {
    _keepAlive?.cancel();
    if (!down) return;
    setState(() => down = false);
    BotLink.instance.move('stop');
  }

  @override
  void dispose() {
    _keepAlive?.cancel();
    if (down) BotLink.instance.move('stop');
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    return Semantics(
      button: true,
      label: widget.label,
      child: Listener(
        onPointerDown: (_) => _start(),
        onPointerUp: (_) => _end(),
        onPointerCancel: (_) => _end(),
        child: AnimatedContainer(
          duration: const Duration(milliseconds: 120),
          width: 76,
          height: 76,
          decoration: BoxDecoration(
            color: down ? Emo.cyan : Emo.surface2,
            borderRadius: BorderRadius.circular(24),
            border: Border.all(color: down ? Emo.cyan : Emo.line),
            boxShadow: down ? [BoxShadow(color: Emo.cyan.withValues(alpha: 0.5), blurRadius: 20)] : null,
          ),
          child: Icon(widget.icon, size: 40, color: down ? Colors.black : Emo.text),
        ),
      ),
    );
  }
}

class _StopButton extends StatelessWidget {
  final VoidCallback onTap;
  const _StopButton({required this.onTap});
  @override
  Widget build(BuildContext context) {
    return GestureDetector(
      onTap: onTap,
      child: Container(
        width: 76,
        height: 76,
        decoration: BoxDecoration(
          color: Emo.red.withValues(alpha: 0.15),
          borderRadius: BorderRadius.circular(24),
          border: Border.all(color: Emo.red.withValues(alpha: 0.6)),
        ),
        child: const Icon(Icons.stop_rounded, size: 40, color: Emo.red),
      ),
    );
  }
}

class _Trick extends StatelessWidget {
  final IconData icon;
  final String label, move;
  const _Trick({required this.icon, required this.label, required this.move});
  @override
  Widget build(BuildContext context) {
    return Material(
      color: Colors.transparent,
      child: InkWell(
        borderRadius: BorderRadius.circular(18),
        onTap: () {
          HapticFeedback.lightImpact();
          BotLink.instance.move(move, steps: 3);
        },
        child: Ink(
          decoration: BoxDecoration(
            color: Emo.surface,
            borderRadius: BorderRadius.circular(18),
            border: Border.all(color: Emo.line),
          ),
          child: Column(mainAxisAlignment: MainAxisAlignment.center, children: [
            Icon(icon, color: Emo.cyan),
            const SizedBox(height: 6),
            Text(label, style: const TextStyle(fontSize: 12, fontWeight: FontWeight.w600)),
          ]),
        ),
      ),
    );
  }
}
