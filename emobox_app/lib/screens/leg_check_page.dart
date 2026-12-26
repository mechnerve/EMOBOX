import 'dart:async';

import 'package:flutter/material.dart';
import 'package:flutter/services.dart';

import '../bot_link.dart';
import '../theme.dart';
import 'leg_check_logic.dart';

/// Guided check of the four leg servos. The robot moves one joint at a time
/// (its screen shows which), you say what you saw. It finds servos that don't
/// move, wires on the wrong pin, and servos mounted the other way round (then it
/// fixes the direction itself). Walking and dancing unlock when it passes.
class LegCheckPage extends StatefulWidget {
  const LegCheckPage({super.key});
  @override
  State<LegCheckPage> createState() => _LegCheckPageState();
}

class _LegCheckPageState extends State<LegCheckPage> {
  final link = BotLink.instance;
  final check = LegCheck();
  bool moving = false;
  Timer? _done;

  @override
  void dispose() {
    _done?.cancel();
    if (link.connected) link.send({'c': 'legtest', 'i': -1}); // stand straight
    super.dispose();
  }

  Future<void> _run(int i) async {
    _done?.cancel();
    setState(() => moving = true);
    await link.send({'c': 'legtest', 'i': i, 'deg': 20});
    _done = Timer(Duration(milliseconds: i == 6 ? 4500 : 3800), () {
      if (mounted) setState(() => moving = false);
    });
  }

  Future<void> _answer(Answer a) async {
    HapticFeedback.selectionClick();
    final actions = check.answer(a, link.legRev);
    for (final act in actions) {
      await link.send(act);
    }
    setState(() {});
    final s = check.step;
    if (s.testIndex != null) {
      await _run(s.testIndex!);
    } else if (check.passed) {
      await link.send({'c': 'legok', 'v': true});
      HapticFeedback.heavyImpact();
    }
  }

  void _restart() {
    setState(() => check.reset());
  }

  @override
  Widget build(BuildContext context) {
    return ListenableBuilder(
      listenable: link,
      builder: (context, _) {
        final s = check.step;
        return Scaffold(
          appBar: AppBar(title: const Text('Leg check')),
          body: !link.connected
              ? const _Center('Connect to the robot first.')
              : !link.hasLegCheck
                  ? const _Center('Update the robot software first (Settings > Robot software). '
                      'The leg check needs robot version 2.6 or newer.')
                  : ListView(padding: const EdgeInsets.fromLTRB(16, 8, 16, 32), children: [
                      ClipRRect(
                        borderRadius: BorderRadius.circular(6),
                        child: LinearProgressIndicator(value: check.progress, minHeight: 6),
                      ),
                      const SizedBox(height: 16),
                      GlowCard(
                        glow: check.passed ? Emo.green : check.failed ? Emo.red : Emo.cyan,
                        child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
                          Text(s.title, style: const TextStyle(fontSize: 20, fontWeight: FontWeight.w800)),
                          const SizedBox(height: 10),
                          Text(s.body, style: const TextStyle(color: Emo.muted, fontSize: 15, height: 1.4)),
                          if (moving) ...[
                            const SizedBox(height: 14),
                            const Row(children: [
                              SizedBox(width: 18, height: 18, child: CircularProgressIndicator(strokeWidth: 2)),
                              SizedBox(width: 10),
                              Text('Watch the robot…', style: TextStyle(color: Emo.cyan)),
                            ]),
                          ],
                        ]),
                      ),
                      if (check.problems.isNotEmpty) ...[
                        const SectionTitle('To fix'),
                        GlowCard(
                          glow: Emo.amber,
                          child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
                            for (final p in check.problems)
                              Padding(
                                padding: const EdgeInsets.only(bottom: 10),
                                child: Row(crossAxisAlignment: CrossAxisAlignment.start, children: [
                                  const Icon(Icons.build_circle_outlined, color: Emo.amber, size: 20),
                                  const SizedBox(width: 8),
                                  Expanded(child: Text(p, style: const TextStyle(height: 1.35))),
                                ]),
                              ),
                          ]),
                        ),
                      ],
                      const SizedBox(height: 16),
                      for (final a in s.answers)
                        Padding(
                          padding: const EdgeInsets.only(bottom: 10),
                          child: a.primary
                              ? FilledButton(
                                  onPressed: moving && a.needsWatch ? null : () => _answer(a),
                                  style: FilledButton.styleFrom(padding: const EdgeInsets.symmetric(vertical: 16)),
                                  child: Text(a.label),
                                )
                              : OutlinedButton(
                                  onPressed: moving && a.needsWatch ? null : () => _answer(a),
                                  style: OutlinedButton.styleFrom(padding: const EdgeInsets.symmetric(vertical: 16)),
                                  child: Text(a.label),
                                ),
                        ),
                      if (s.testIndex != null)
                        TextButton.icon(
                          onPressed: moving ? null : () => _run(s.testIndex!),
                          icon: const Icon(Icons.replay),
                          label: const Text('Show me again'),
                        ),
                      if (check.failed || check.passed)
                        TextButton.icon(
                          onPressed: _restart,
                          icon: const Icon(Icons.restart_alt),
                          label: Text(check.passed ? 'Run the check again' : 'I fixed it - check again'),
                        ),
                    ]),
        );
      },
    );
  }
}

class _Center extends StatelessWidget {
  const _Center(this.text);
  final String text;
  @override
  Widget build(BuildContext context) => Center(
        child: Padding(
          padding: const EdgeInsets.all(32),
          child: Text(text, textAlign: TextAlign.center, style: const TextStyle(color: Emo.muted, fontSize: 15)),
        ),
      );
}
