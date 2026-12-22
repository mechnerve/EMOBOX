import 'dart:async';

import 'package:flutter/material.dart';
import 'package:flutter_blue_plus/flutter_blue_plus.dart';

import '../bot_link.dart';
import '../theme.dart';
import '../widgets/robot_face.dart';

/// Finds EMOBOX robots nearby and connects. Re-connects to the last robot by itself.
class ConnectScreen extends StatefulWidget {
  const ConnectScreen({super.key});
  @override
  State<ConnectScreen> createState() => _ConnectScreenState();
}

class _ConnectScreenState extends State<ConnectScreen> with SingleTickerProviderStateMixin {
  final link = BotLink.instance;
  List<ScanResult> results = [];
  bool scanning = false;
  String? lastId;
  StreamSubscription<List<ScanResult>>? _resSub;
  StreamSubscription<bool>? _scanSub;
  late final AnimationController _pulse = AnimationController(vsync: this, duration: const Duration(seconds: 2))..repeat();

  @override
  void initState() {
    super.initState();
    _resSub = FlutterBluePlus.scanResults.listen((r) {
      if (!mounted) return;
      setState(() => results = r);
      // auto-connect to the robot we used last time
      if (lastId != null && link.status == LinkStatus.offline) {
        for (final s in r) {
          if (s.device.remoteId.str == lastId) {
            link.connect(s.device);
            break;
          }
        }
      }
    });
    _scanSub = FlutterBluePlus.isScanning.listen((s) {
      if (mounted) setState(() => scanning = s);
    });
    _start();
  }

  Future<void> _start() async {
    lastId = await link.lastDeviceId();
    // The Android background service may already hold a link to the robot:
    // then connect straight away, no scan needed.
    if (lastId != null && await link.ensurePermissions()) {
      try {
        final linked = await FlutterBluePlus.systemDevices([BotLink.serviceUuid]);
        for (final d in linked) {
          if (d.remoteId.str == lastId) {
            await link.connect(d);
            if (link.connected) return;
          }
        }
      } catch (_) {}
    }
    await link.startScan();
    if (mounted) setState(() {});
  }

  @override
  void dispose() {
    _resSub?.cancel();
    _scanSub?.cancel();
    _pulse.dispose();
    super.dispose();
  }

  String _name(ScanResult r) {
    if (r.device.platformName.isNotEmpty) return r.device.platformName;
    if (r.advertisementData.advName.isNotEmpty) return r.advertisementData.advName;
    return 'EMOBOX';
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      body: SafeArea(
        child: ListenableBuilder(
          listenable: link,
          builder: (context, _) {
            final busy = link.status == LinkStatus.connecting;
            return ListView(
              padding: const EdgeInsets.fromLTRB(20, 24, 20, 32),
              children: [
                const Text('EMOBOX', style: TextStyle(fontSize: 30, fontWeight: FontWeight.w900, letterSpacing: 4)),
                const SizedBox(height: 4),
                const Text('Your desk robot', style: TextStyle(color: Emo.muted)),
                const SizedBox(height: 28),
                Center(
                  child: SizedBox(
                    width: 260,
                    height: 260,
                    child: Stack(alignment: Alignment.center, children: [
                      if (scanning || busy)
                        AnimatedBuilder(
                          animation: _pulse,
                          builder: (_, __) => CustomPaint(size: const Size(260, 260), painter: _RadarPainter(_pulse.value)),
                        ),
                      RobotFace(mood: busy ? 'surprised' : 'neutral', color: Emo.cyan, diameter: 170),
                    ]),
                  ),
                ),
                const SizedBox(height: 18),
                Center(
                  child: Text(
                    busy
                        ? 'Connecting…'
                        : scanning
                            ? 'Looking for your EMOBOX…'
                            : results.isEmpty
                                ? 'Switch the robot on, then tap Search'
                                : 'Tap your robot to connect',
                    style: const TextStyle(fontSize: 16, fontWeight: FontWeight.w600),
                  ),
                ),
                if (link.error != null) ...[
                  const SizedBox(height: 16),
                  GlowCard(
                    glow: Emo.red,
                    child: Row(children: [
                      const Icon(Icons.error_outline, color: Emo.red),
                      const SizedBox(width: 12),
                      Expanded(child: Text(link.error!)),
                    ]),
                  ),
                ],
                const SizedBox(height: 20),
                for (final r in results)
                  Padding(
                    padding: const EdgeInsets.only(bottom: 10),
                    child: Material(
                      color: Colors.transparent,
                      child: InkWell(
                        borderRadius: BorderRadius.circular(22),
                        onTap: busy ? null : () => link.connect(r.device),
                        child: GlowCard(
                          glow: r.device.remoteId.str == lastId ? Emo.cyan : null,
                          child: Row(children: [
                            const Icon(Icons.smart_toy_outlined, color: Emo.cyan, size: 30),
                            const SizedBox(width: 14),
                            Expanded(
                              child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
                                Text(_name(r), style: const TextStyle(fontSize: 17, fontWeight: FontWeight.w700)),
                                const SizedBox(height: 2),
                                Text(r.device.remoteId.str == lastId ? 'Your robot' : 'Nearby',
                                    style: const TextStyle(color: Emo.muted, fontSize: 13)),
                              ]),
                            ),
                            _SignalBars(rssi: r.rssi),
                            const SizedBox(width: 8),
                            const Icon(Icons.chevron_right, color: Emo.muted),
                          ]),
                        ),
                      ),
                    ),
                  ),
                const SizedBox(height: 10),
                FilledButton.icon(
                  onPressed: scanning || busy ? null : _start,
                  icon: const Icon(Icons.radar),
                  label: Text(scanning ? 'Searching…' : 'Search'),
                ),
                const SizedBox(height: 16),
                const Text(
                  'Tip: the robot does not appear in the phone\'s own Bluetooth list – that is normal. '
                  'Only this app connects to it.',
                  textAlign: TextAlign.center,
                  style: TextStyle(color: Emo.muted, fontSize: 12),
                ),
              ],
            );
          },
        ),
      ),
    );
  }
}

class _SignalBars extends StatelessWidget {
  final int rssi;
  const _SignalBars({required this.rssi});
  @override
  Widget build(BuildContext context) {
    final level = rssi > -60 ? 4 : rssi > -70 ? 3 : rssi > -80 ? 2 : 1;
    return Row(
      crossAxisAlignment: CrossAxisAlignment.end,
      children: [
        for (int i = 1; i <= 4; i++)
          Container(
            width: 4,
            height: 5.0 + i * 4,
            margin: const EdgeInsets.only(left: 2),
            decoration: BoxDecoration(
              color: i <= level ? Emo.cyan : Emo.line,
              borderRadius: BorderRadius.circular(2),
            ),
          ),
      ],
    );
  }
}

class _RadarPainter extends CustomPainter {
  final double v;
  _RadarPainter(this.v);
  @override
  void paint(Canvas canvas, Size size) {
    final c = size.center(Offset.zero);
    for (int i = 0; i < 3; i++) {
      final p = (v + i / 3) % 1.0;
      canvas.drawCircle(
        c,
        85 + p * 45,
        Paint()
          ..style = PaintingStyle.stroke
          ..strokeWidth = 2
          ..color = Emo.cyan.withValues(alpha: (1 - p) * 0.5),
      );
    }
  }

  @override
  bool shouldRepaint(_RadarPainter o) => o.v != v;
}
