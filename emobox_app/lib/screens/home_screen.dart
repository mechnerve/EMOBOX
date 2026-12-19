import 'package:flutter/material.dart';

import '../bot_link.dart';
import 'alerts_tab.dart';
import 'face_tab.dart';
import 'modes_tab.dart';
import 'play_tab.dart';
import 'settings_tab.dart';

class HomeScreen extends StatefulWidget {
  const HomeScreen({super.key});
  @override
  State<HomeScreen> createState() => _HomeScreenState();
}

class _HomeScreenState extends State<HomeScreen> {
  int tab = 0;
  final link = BotLink.instance;

  @override
  Widget build(BuildContext context) {
    const tabs = [FaceTab(), ModesTab(), PlayTab(), AlertsTab(), SettingsTab()];
    return ListenableBuilder(
      listenable: link,
      builder: (context, _) {
        final bat = link.state['bat'] as int?;
        return Scaffold(
          appBar: AppBar(
            title: Text(link.robotName),
            actions: [
              if (bat != null && bat >= 0)
                Padding(
                  padding: const EdgeInsets.only(right: 8),
                  child: Chip(
                    avatar: Icon(_batteryIcon(bat), size: 18),
                    label: Text('$bat%'),
                  ),
                ),
              Padding(
                padding: const EdgeInsets.only(right: 12),
                child: Chip(label: Text((link.state['mode'] ?? '...').toString())),
              ),
            ],
          ),
          body: SafeArea(
            child: Column(children: [
              if (!link.lastSendOk)
                Material(
                  color: Theme.of(context).colorScheme.errorContainer,
                  child: ListTile(
                    dense: true,
                    leading: const Icon(Icons.error_outline),
                    title: const Text('The robot did not receive the last command.'),
                    subtitle: const Text('Move closer, or tap here to reconnect.'),
                    onTap: () async {
                      final d = link.device;
                      await link.disconnect();
                      if (d != null) await link.connect(d);
                    },
                  ),
                ),
              Expanded(child: tabs[tab]),
            ]),
          ),
          bottomNavigationBar: NavigationBar(
            selectedIndex: tab,
            onDestinationSelected: (i) => setState(() => tab = i),
            destinations: const [
              NavigationDestination(icon: Icon(Icons.visibility_outlined), label: 'Face'),
              NavigationDestination(icon: Icon(Icons.auto_awesome_outlined), label: 'Modes'),
              NavigationDestination(icon: Icon(Icons.sports_esports_outlined), label: 'Play'),
              NavigationDestination(icon: Icon(Icons.notifications_outlined), label: 'Alerts'),
              NavigationDestination(icon: Icon(Icons.settings_outlined), label: 'Settings'),
            ],
          ),
        );
      },
    );
  }

  IconData _batteryIcon(int p) {
    if (p > 85) return Icons.battery_full;
    if (p > 60) return Icons.battery_5_bar;
    if (p > 35) return Icons.battery_3_bar;
    if (p > 15) return Icons.battery_2_bar;
    return Icons.battery_alert;
  }
}
