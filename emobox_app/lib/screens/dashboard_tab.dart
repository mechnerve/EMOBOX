import 'package:flutter/material.dart';
import 'package:flutter/services.dart';

import '../bot_link.dart';
import '../notif_forwarder.dart';
import '../theme.dart';
import '../widgets/robot_face.dart';
import 'alerts_page.dart';

const robotModes = <(String, IconData, String)>[
  ('pet', Icons.pets, 'Pet'),
  ('clock', Icons.schedule, 'Clock'),
  ('dance', Icons.music_note, 'Dance'),
  ('sleep', Icons.bedtime, 'Sleep'),
];

const moodList = <(String, String)>[
  ('happy', '😊'),
  ('love', '😍'),
  ('excited', '🤩'),
  ('surprised', '😮'),
  ('sad', '😢'),
  ('angry', '😠'),
  ('sleepy', '😴'),
  ('neutral', '😐'),
];

/// Home: live face, what the robot is doing, quick controls.
class DashboardTab extends StatelessWidget {
  const DashboardTab({super.key});

  @override
  Widget build(BuildContext context) {
    final link = BotLink.instance;
    return ListenableBuilder(
      listenable: Listenable.merge([link, NotifForwarder.instance]),
      builder: (context, _) {
        final mode = (link.state['mode'] ?? 'pet').toString();
        final mood = (link.state['mood'] ?? 'neutral').toString();
        final col = rgb(parseHex(link.cfg['col'] as String?, 0x33E0FF));
        final walking = link.state['move'] == true;
        return ListView(
          padding: const EdgeInsets.fromLTRB(16, 4, 16, 24),
          children: [
            Center(
              child: RobotFace(
                mood: mood,
                color: col,
                size: ((link.cfg['size'] as num?) ?? 100).toDouble(),
                brightness: ((link.cfg['bright'] as num?) ?? 85).toDouble(),
                sleeping: mode == 'sleep',
                diameter: 210,
              ),
            ),
            const SizedBox(height: 14),
            Center(
              child: Text(
                mode == 'sleep'
                    ? 'Sleeping – tap a mode to wake'
                    : walking
                        ? 'Moving…'
                        : 'Feeling ${mood == 'neutral' ? 'calm' : mood}',
                style: const TextStyle(color: Emo.muted, fontSize: 15),
              ),
            ),
            const SectionTitle('Mode'),
            Row(children: [
              for (final m in robotModes)
                Expanded(
                  child: Padding(
                    padding: const EdgeInsets.symmetric(horizontal: 4),
                    child: _ModeButton(
                      icon: m.$2,
                      label: m.$3,
                      selected: mode == m.$1,
                      onTap: () {
                        HapticFeedback.lightImpact();
                        link.mode(m.$1);
                      },
                    ),
                  ),
                ),
            ]),
            const SectionTitle('Quick mood'),
            SizedBox(
              height: 64,
              child: ListView.separated(
                scrollDirection: Axis.horizontal,
                itemCount: moodList.length,
                separatorBuilder: (_, __) => const SizedBox(width: 10),
                itemBuilder: (_, i) {
                  final m = moodList[i];
                  final sel = mood == m.$1;
                  return GestureDetector(
                    onTap: () {
                      HapticFeedback.selectionClick();
                      link.mood(m.$1, ms: m.$1 == 'neutral' ? 0 : 15000);
                    },
                    child: AnimatedContainer(
                      duration: const Duration(milliseconds: 200),
                      width: 64,
                      decoration: BoxDecoration(
                        color: sel ? Emo.cyan.withValues(alpha: 0.18) : Emo.surface,
                        borderRadius: BorderRadius.circular(18),
                        border: Border.all(color: sel ? Emo.cyan : Emo.line),
                      ),
                      alignment: Alignment.center,
                      child: Text(m.$2, style: const TextStyle(fontSize: 28)),
                    ),
                  );
                },
              ),
            ),
            const SectionTitle('Phone notifications'),
            _NotifCard(onOpen: () => Navigator.of(context).push(MaterialPageRoute(builder: (_) => const AlertsPage()))),
          ],
        );
      },
    );
  }
}

class _ModeButton extends StatelessWidget {
  final IconData icon;
  final String label;
  final bool selected;
  final VoidCallback onTap;
  const _ModeButton({required this.icon, required this.label, required this.selected, required this.onTap});

  @override
  Widget build(BuildContext context) {
    return GestureDetector(
      onTap: onTap,
      child: AnimatedContainer(
        duration: const Duration(milliseconds: 220),
        height: 84,
        decoration: BoxDecoration(
          color: selected ? Emo.cyan.withValues(alpha: 0.16) : Emo.surface,
          borderRadius: BorderRadius.circular(20),
          border: Border.all(color: selected ? Emo.cyan : Emo.line, width: selected ? 1.5 : 1),
          boxShadow: selected ? [BoxShadow(color: Emo.cyan.withValues(alpha: 0.25), blurRadius: 16)] : null,
        ),
        child: Column(mainAxisAlignment: MainAxisAlignment.center, children: [
          Icon(icon, color: selected ? Emo.cyan : Emo.muted, size: 26),
          const SizedBox(height: 6),
          Text(label, style: TextStyle(fontWeight: FontWeight.w700, color: selected ? Emo.cyan : Emo.text, fontSize: 13)),
        ]),
      ),
    );
  }
}

class _NotifCard extends StatelessWidget {
  final VoidCallback onOpen;
  const _NotifCard({required this.onOpen});

  @override
  Widget build(BuildContext context) {
    final fw = NotifForwarder.instance;
    final on = fw.supported && fw.enabled && fw.permissionGranted;
    return Material(
      color: Colors.transparent,
      child: InkWell(
        borderRadius: BorderRadius.circular(22),
        onTap: onOpen,
        child: GlowCard(
          glow: on ? Emo.green : null,
          child: Row(children: [
            Icon(on ? Icons.notifications_active : Icons.notifications_off_outlined, color: on ? Emo.green : Emo.muted),
            const SizedBox(width: 14),
            Expanded(
              child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
                Text(on ? 'Showing your notifications' : 'Notifications are off',
                    style: const TextStyle(fontWeight: FontWeight.w700)),
                const SizedBox(height: 2),
                Text(
                  !fw.supported
                      ? 'Only available on Android'
                      : fw.lastForwarded.isNotEmpty
                          ? 'Last: ${fw.lastForwarded}'
                          : 'Tap to choose which apps',
                  maxLines: 1,
                  overflow: TextOverflow.ellipsis,
                  style: const TextStyle(color: Emo.muted, fontSize: 13),
                ),
              ]),
            ),
            const Icon(Icons.chevron_right, color: Emo.muted),
          ]),
        ),
      ),
    );
  }
}
