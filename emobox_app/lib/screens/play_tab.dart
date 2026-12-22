import 'dart:async';

import 'package:flutter/material.dart';
import 'package:flutter/services.dart';

import '../bot_link.dart';
import '../theme.dart';

/// Rock-paper-scissors against the robot, and quick reactions.
class PlayTab extends StatefulWidget {
  const PlayTab({super.key});
  @override
  State<PlayTab> createState() => _PlayTabState();
}

class _PlayTabState extends State<PlayTab> {
  final link = BotLink.instance;
  StreamSubscription<Map<String, dynamic>>? _sub;
  Timer? _timeout;
  int you = 0, bot = 0, draws = 0;
  String? lastYou, lastBot, lastRes;
  bool waiting = false;

  static const names = {'rock': 'Rock', 'paper': 'Paper', 'scissors': 'Scissors'};
  static const icons = {'rock': '✊', 'paper': '✋', 'scissors': '✌️'};

  @override
  void initState() {
    super.initState();
    _sub = link.events.listen((e) {
      if (e['e'] != 'rps' || !mounted) return;
      _timeout?.cancel();
      setState(() {
        waiting = false;
        lastBot = e['bot'] as String?;
        lastRes = e['res'] as String?; // win = you won, lose = robot won, draw
        if (lastRes == 'win') you++;
        if (lastRes == 'lose') bot++;
        if (lastRes == 'draw') draws++;
      });
      HapticFeedback.mediumImpact();
    });
  }

  @override
  void dispose() {
    _sub?.cancel();
    _timeout?.cancel();
    super.dispose();
  }

  void play(String v) {
    HapticFeedback.selectionClick();
    setState(() {
      waiting = true;
      lastYou = v;
      lastBot = null;
      lastRes = null;
    });
    link.send({'c': 'rps', 'v': v});
    _timeout?.cancel();
    _timeout = Timer(const Duration(seconds: 5), () {
      if (mounted && waiting) setState(() => waiting = false);
    });
  }

  @override
  Widget build(BuildContext context) {
    final (resultText, resultColor) = switch (lastRes) {
      'win' => ('You win! 🎉', Emo.green),
      'lose' => ('Robot wins 🤖', Emo.pink),
      'draw' => ('Draw', Emo.amber),
      _ => (waiting ? 'Robot is thinking…' : 'Pick one', Emo.muted),
    };
    return ListView(
      padding: const EdgeInsets.fromLTRB(16, 4, 16, 24),
      children: [
        const SectionTitle('Rock · Paper · Scissors'),
        GlowCard(
          glow: lastRes == null ? null : resultColor,
          child: Column(children: [
            Row(mainAxisAlignment: MainAxisAlignment.spaceEvenly, children: [
              _score('You', you, Emo.green),
              _score('Draw', draws, Emo.amber),
              _score('Robot', bot, Emo.pink),
            ]),
            const SizedBox(height: 18),
            Row(mainAxisAlignment: MainAxisAlignment.spaceEvenly, children: [
              _hand('You', lastYou),
              const Text('VS', style: TextStyle(color: Emo.muted, fontWeight: FontWeight.w900, letterSpacing: 2)),
              _hand('Robot', lastBot),
            ]),
            const SizedBox(height: 14),
            AnimatedSwitcher(
              duration: const Duration(milliseconds: 250),
              child: Text(resultText,
                  key: ValueKey(resultText),
                  style: TextStyle(fontSize: 22, fontWeight: FontWeight.w800, color: resultColor)),
            ),
          ]),
        ),
        const SizedBox(height: 16),
        Row(children: [
          for (final k in ['rock', 'paper', 'scissors'])
            Expanded(
              child: Padding(
                padding: const EdgeInsets.symmetric(horizontal: 5),
                child: Material(
                  color: Colors.transparent,
                  child: InkWell(
                    borderRadius: BorderRadius.circular(20),
                    onTap: waiting ? null : () => play(k),
                    child: Ink(
                      height: 104,
                      decoration: BoxDecoration(
                        color: Emo.surface2,
                        borderRadius: BorderRadius.circular(20),
                        border: Border.all(color: lastYou == k ? Emo.cyan : Emo.line),
                      ),
                      child: Column(mainAxisAlignment: MainAxisAlignment.center, children: [
                        Text(icons[k]!, style: const TextStyle(fontSize: 36)),
                        const SizedBox(height: 4),
                        Text(names[k]!, style: const TextStyle(fontWeight: FontWeight.w700)),
                      ]),
                    ),
                  ),
                ),
              ),
            ),
        ]),
        Align(
          alignment: Alignment.center,
          child: TextButton(onPressed: () => setState(() => you = bot = draws = 0), child: const Text('Reset score')),
        ),
        const SectionTitle('Quick reactions'),
        Wrap(spacing: 10, runSpacing: 10, children: [
          _react('👋  Say hi', () async {
            await link.mood('happy', ms: 3000);
            await link.move('swing', steps: 2);
          }),
          _react('😍  Love you', () => link.mood('love', ms: 5000)),
          _react('😮  Boo!', () async {
            await link.mood('surprised', ms: 3000);
            await link.move('shake', steps: 2);
          }),
          _react('🎉  Party', () => link.move('dance')),
          _react('😴  Good night', () => link.mode('sleep')),
        ]),
      ],
    );
  }

  Widget _react(String label, Future<void> Function() f) => ActionChip(
        label: Text(label),
        padding: const EdgeInsets.symmetric(horizontal: 8, vertical: 10),
        onPressed: () {
          HapticFeedback.lightImpact();
          f();
        },
      );

  Widget _score(String label, int n, Color c) => Column(children: [
        Text('$n', style: TextStyle(fontSize: 34, fontWeight: FontWeight.w900, color: c)),
        Text(label, style: const TextStyle(color: Emo.muted)),
      ]);

  Widget _hand(String who, String? v) => Column(children: [
        AnimatedSwitcher(
          duration: const Duration(milliseconds: 250),
          transitionBuilder: (c, a) => ScaleTransition(scale: a, child: c),
          child: Text(v == null ? '❔' : (icons[v] ?? '❔'), key: ValueKey('$who$v'), style: const TextStyle(fontSize: 56)),
        ),
        Text(who, style: const TextStyle(color: Emo.muted)),
      ]);
}
