import 'dart:async';

import 'package:flutter/material.dart';
import 'package:flutter/services.dart';

import '../bot_link.dart';
import '../robot_updates.dart';
import '../theme.dart';
import '../updates.dart';
import 'dashboard_tab.dart';
import 'face_tab.dart';
import 'leg_check_page.dart';
import 'move_tab.dart';
import 'play_tab.dart';
import 'robot_update_section.dart';
import 'settings_tab.dart';

class HomeShell extends StatefulWidget {
  const HomeShell({super.key});
  @override
  State<HomeShell> createState() => _HomeShellState();
}

class _HomeShellState extends State<HomeShell> {
  int tab = 0;
  final link = BotLink.instance;
  StreamSubscription<Map<String, dynamic>>? _events;
  bool _askingLegs = false;

  @override
  void initState() {
    super.initState();
    AppUpdates.instance.refresh();
    RobotUpdates.instance.check();
    WidgetsBinding.instance.addPostFrameCallback((_) => AppUpdates.instance.askNotificationsOnce());
    _events = link.events.listen((e) {
      if (e['e'] == 'legcheck') _askLegCheck();
    });
  }

  @override
  void dispose() {
    _events?.cancel();
    super.dispose();
  }

  // The robot refused to walk or dance: the leg check has not passed yet.
  Future<void> _askLegCheck() async {
    if (_askingLegs || !mounted) return;
    _askingLegs = true;
    final go = await showDialog<bool>(
      context: context,
      builder: (c) => AlertDialog(
        title: const Text('Leg check first'),
        content: const Text('Before walking or dancing, check that all four leg servos move the right way. '
            'A servo turning backwards makes the robot walk in circles and fall when dancing. About a minute.'),
        actions: [
          TextButton(onPressed: () => Navigator.pop(c, false), child: const Text('Later')),
          FilledButton(onPressed: () => Navigator.pop(c, true), child: const Text('Check now')),
        ],
      ),
    );
    _askingLegs = false;
    if (go == true && mounted) {
      await Navigator.of(context).push(MaterialPageRoute(builder: (_) => const LegCheckPage()));
    }
  }

  @override
  Widget build(BuildContext context) {
    const tabs = [DashboardTab(), FaceTab(), MoveTab(), PlayTab(), SettingsTab()];
    return ListenableBuilder(
      listenable: Listenable.merge([link, AppUpdates.instance, RobotUpdates.instance]),
      builder: (context, _) {
        return Scaffold(
          appBar: AppBar(
            title: Text(link.robotName.toUpperCase()),
            actions: [
              Padding(padding: const EdgeInsets.only(right: 14), child: _StatusPill(status: link.status)),
            ],
          ),
          body: Column(children: [
            AnimatedSize(
              duration: const Duration(milliseconds: 250),
              child: _banner(),
            ),
            Expanded(
              child: AnimatedSwitcher(
                duration: const Duration(milliseconds: 220),
                child: KeyedSubtree(key: ValueKey(tab), child: tabs[tab]),
              ),
            ),
          ]),
          bottomNavigationBar: NavigationBar(
            selectedIndex: tab,
            height: 68,
            onDestinationSelected: (i) {
              HapticFeedback.selectionClick();
              setState(() => tab = i);
            },
            destinations: const [
              NavigationDestination(icon: Icon(Icons.home_outlined), selectedIcon: Icon(Icons.home), label: 'Home'),
              NavigationDestination(icon: Icon(Icons.visibility_outlined), selectedIcon: Icon(Icons.visibility), label: 'Face'),
              NavigationDestination(icon: Icon(Icons.directions_walk_outlined), selectedIcon: Icon(Icons.directions_walk), label: 'Move'),
              NavigationDestination(icon: Icon(Icons.sports_esports_outlined), selectedIcon: Icon(Icons.sports_esports), label: 'Play'),
              NavigationDestination(icon: Icon(Icons.tune_outlined), selectedIcon: Icon(Icons.tune), label: 'Settings'),
            ],
          ),
        );
      },
    );
  }

  Widget _banner() {
    final ru = RobotUpdates.instance;
    if (ru.busy) return const SizedBox(width: double.infinity); // the update dialog says it all
    if (link.status == LinkStatus.reconnecting) {
      return _Banner(
        color: Emo.amber,
        icon: Icons.bluetooth_searching,
        text: 'Robot out of reach – reconnecting…',
        action: 'Stop',
        onAction: link.disconnect,
      );
    }
    if (link.linkProblem && link.connected) {
      return _Banner(
        color: Emo.red,
        icon: Icons.warning_amber_rounded,
        text: 'The robot is not confirming commands. Move closer.',
        action: 'Reconnect',
        onAction: () async {
          final d = link.device;
          await link.disconnect();
          if (d != null) await link.connect(d);
        },
      );
    }
    if (ru.available && link.canUpdateOverBluetooth) {
      return _Banner(
        color: Emo.cyan,
        icon: Icons.memory,
        text: 'New robot software ${ru.latestVersion} is ready.',
        action: 'Update',
        onAction: () => showRobotUpdate(context),
      );
    }
    if (AppUpdates.instance.ready) {
      return _Banner(
        color: Emo.green,
        icon: Icons.system_update,
        text: 'A new version of EMOBOX is ready.',
        action: 'Install',
        onAction: AppUpdates.instance.installNow,
      );
    }
    return const SizedBox(width: double.infinity);
  }
}

class _Banner extends StatelessWidget {
  final Color color;
  final IconData icon;
  final String text, action;
  final VoidCallback onAction;
  const _Banner({required this.color, required this.icon, required this.text, required this.action, required this.onAction});

  @override
  Widget build(BuildContext context) {
    return Container(
      width: double.infinity,
      margin: const EdgeInsets.fromLTRB(16, 0, 16, 8),
      padding: const EdgeInsets.fromLTRB(14, 6, 6, 6),
      decoration: BoxDecoration(
        color: color.withValues(alpha: 0.12),
        borderRadius: BorderRadius.circular(16),
        border: Border.all(color: color.withValues(alpha: 0.5)),
      ),
      child: Row(children: [
        Icon(icon, color: color, size: 20),
        const SizedBox(width: 10),
        Expanded(child: Text(text, style: const TextStyle(fontSize: 13))),
        TextButton(onPressed: onAction, child: Text(action, style: TextStyle(color: color, fontWeight: FontWeight.w700))),
      ]),
    );
  }
}

class _StatusPill extends StatelessWidget {
  final LinkStatus status;
  const _StatusPill({required this.status});

  @override
  Widget build(BuildContext context) {
    final (color, label) = switch (status) {
      LinkStatus.connected => (Emo.green, 'Connected'),
      LinkStatus.reconnecting => (Emo.amber, 'Reconnecting'),
      LinkStatus.connecting => (Emo.amber, 'Connecting'),
      LinkStatus.offline => (Emo.muted, 'Offline'),
    };
    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 12, vertical: 6),
      decoration: BoxDecoration(
        color: color.withValues(alpha: 0.12),
        borderRadius: BorderRadius.circular(20),
        border: Border.all(color: color.withValues(alpha: 0.45)),
      ),
      child: Row(mainAxisSize: MainAxisSize.min, children: [
        Container(
          width: 8,
          height: 8,
          decoration: BoxDecoration(
            color: color,
            shape: BoxShape.circle,
            boxShadow: [BoxShadow(color: color.withValues(alpha: 0.7), blurRadius: 6)],
          ),
        ),
        const SizedBox(width: 8),
        Text(label, style: TextStyle(color: color, fontSize: 12, fontWeight: FontWeight.w700)),
      ]),
    );
  }
}
