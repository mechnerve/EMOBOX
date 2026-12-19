import 'dart:async';

import 'package:flutter/material.dart';

import '../bot_link.dart';

/// Rock-paper-scissors against the robot. The robot picks, shows the result on
/// its face and reacts with a mood; it reports back with {"t":"ev","e":"rps",...}.
class PlayTab extends StatefulWidget {
  const PlayTab({super.key});
  @override
  State<PlayTab> createState() => _PlayTabState();
}

class _PlayTabState extends State<PlayTab> {
  final link = BotLink.instance;
  StreamSubscription<Map<String, dynamic>>? _sub;
  int you = 0, bot = 0, draws = 0;
  String? lastYou, lastBot, lastRes;
  bool waiting = false;

  static const names = {'rock': 'Rock', 'paper': 'Paper', 'scissors': 'Scissors'};
  static const icons = {'rock': '✊', 'paper': '✋', 'scissors': '✌️'};

  @override
  void initState() {
    super.initState();
    _sub = link.events.listen((e) {
      if (e['e'] != 'rps') return;
      setState(() {
        waiting = false;
        lastBot = e['bot'] as String?;
        lastRes = e['res'] as String?; // win = you won, lose = robot won, draw
        if (lastRes == 'win') you++;
        if (lastRes == 'lose') bot++;
        if (lastRes == 'draw') draws++;
      });
    });
  }

  @override
  void dispose() {
    _sub?.cancel();
    super.dispose();
  }

  void play(String v) {
    setState(() {
      waiting = true;
      lastYou = v;
      lastBot = null;
      lastRes = null;
    });
    link.send({'c': 'rps', 'v': v});
    Future.delayed(const Duration(seconds: 6), () {
      if (mounted && waiting) setState(() => waiting = false);
    });
  }

  @override
  Widget build(BuildContext context) {
    final t = Theme.of(context).textTheme;
    final resultText = switch (lastRes) {
      'win' => 'You win! 🎉',
      'lose' => 'Robot wins 🤖',
      'draw' => 'Draw',
      _ => waiting ? 'Robot is thinking...' : 'Pick one',
    };
    return ListView(
      padding: const EdgeInsets.all(16),
      children: [
        Text('Rock  Paper  Scissors', style: t.titleLarge, textAlign: TextAlign.center),
        const SizedBox(height: 16),
        Row(mainAxisAlignment: MainAxisAlignment.spaceEvenly, children: [
          _score('You', you),
          _score('Draw', draws),
          _score('Robot', bot),
        ]),
        const SizedBox(height: 24),
        Row(mainAxisAlignment: MainAxisAlignment.spaceEvenly, children: [
          _hand('You', lastYou),
          Text('vs', style: t.titleMedium),
          _hand('Robot', lastBot),
        ]),
        const SizedBox(height: 16),
        Text(resultText, style: t.headlineSmall, textAlign: TextAlign.center),
        const SizedBox(height: 24),
        Row(mainAxisAlignment: MainAxisAlignment.spaceEvenly, children: [
          for (final k in ['rock', 'paper', 'scissors'])
            FilledButton.tonal(
              style: FilledButton.styleFrom(padding: const EdgeInsets.all(18)),
              onPressed: waiting ? null : () => play(k),
              child: Column(children: [Text(icons[k]!, style: const TextStyle(fontSize: 34)), Text(names[k]!)]),
            ),
        ]),
        const SizedBox(height: 24),
        TextButton(
          onPressed: () => setState(() => you = bot = draws = 0),
          child: const Text('Reset score'),
        ),
        const Divider(height: 32),
        Text('Quick reactions', style: t.titleMedium),
        const SizedBox(height: 8),
        Wrap(spacing: 8, runSpacing: 8, children: [
          ActionChip(label: const Text('👋 Say hi'), onPressed: () => link.send({'c': 'mood', 'v': 'happy', 'ms': 3000}).then((_) => link.move('swing', steps: 2))),
          ActionChip(label: const Text('😍 Love you'), onPressed: () => link.mood('love', ms: 5000)),
          ActionChip(label: const Text('😮 Boo!'), onPressed: () => link.mood('surprised', ms: 3000).then((_) => link.move('shake', steps: 2))),
          ActionChip(label: const Text('😴 Good night'), onPressed: () => link.mode('sleep')),
        ]),
      ],
    );
  }

  Widget _score(String label, int n) => Column(children: [
        Text('$n', style: Theme.of(context).textTheme.displaySmall),
        Text(label),
      ]);

  Widget _hand(String who, String? v) => Column(children: [
        Text(v == null ? '❔' : (icons[v] ?? '❔'), style: const TextStyle(fontSize: 56)),
        Text(who),
      ]);
}
