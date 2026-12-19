import 'dart:async';

import 'package:flutter/material.dart';
import 'package:flutter_blue_plus/flutter_blue_plus.dart';

import '../bot_link.dart';

/// Finds EMOBOX robots nearby and connects. Re-connects to the last robot by itself.
class ConnectScreen extends StatefulWidget {
  const ConnectScreen({super.key});
  @override
  State<ConnectScreen> createState() => _ConnectScreenState();
}

class _ConnectScreenState extends State<ConnectScreen> {
  final link = BotLink.instance;
  List<ScanResult> results = [];
  bool scanning = false;
  String? lastId;
  StreamSubscription<List<ScanResult>>? _resSub;
  StreamSubscription<bool>? _scanSub;

  @override
  void initState() {
    super.initState();
    _resSub = FlutterBluePlus.scanResults.listen((r) {
      setState(() => results = r);
      // auto-connect to the robot we used last time
      if (lastId != null && !link.connecting) {
        for (final s in r) {
          if (s.device.remoteId.str == lastId) {
            link.connect(s.device);
            break;
          }
        }
      }
    });
    _scanSub = FlutterBluePlus.isScanning.listen((s) => setState(() => scanning = s));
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
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final cs = Theme.of(context).colorScheme;
    return Scaffold(
      appBar: AppBar(title: const Text('EMOBOX')),
      body: ListenableBuilder(
        listenable: link,
        builder: (context, _) => ListView(
          padding: const EdgeInsets.all(16),
          children: [
            Icon(Icons.smart_toy_outlined, size: 96, color: cs.primary),
            const SizedBox(height: 12),
            Text(
              link.connecting
                  ? 'Connecting...'
                  : scanning
                      ? 'Looking for your EMOBOX...'
                      : 'Switch the robot on, then tap Search.',
              textAlign: TextAlign.center,
              style: Theme.of(context).textTheme.titleMedium,
            ),
            if (link.connecting || scanning)
              const Padding(padding: EdgeInsets.all(16), child: Center(child: CircularProgressIndicator())),
            if (link.error != null)
              Card(
                color: cs.errorContainer,
                child: Padding(
                  padding: const EdgeInsets.all(12),
                  child: Text(link.error!, style: TextStyle(color: cs.onErrorContainer)),
                ),
              ),
            const SizedBox(height: 8),
            for (final r in results)
              Card(
                child: ListTile(
                  leading: const Icon(Icons.bluetooth),
                  title: Text(r.device.platformName.isNotEmpty
                      ? r.device.platformName
                      : (r.advertisementData.advName.isNotEmpty ? r.advertisementData.advName : 'EMOBOX')),
                  subtitle: Text('Signal ${r.rssi} dBm${r.device.remoteId.str == lastId ? '  -  last used' : ''}'),
                  trailing: FilledButton(
                    onPressed: link.connecting ? null : () => link.connect(r.device),
                    child: const Text('Connect'),
                  ),
                ),
              ),
            const SizedBox(height: 16),
            FilledButton.icon(
              onPressed: scanning || link.connecting ? null : _start,
              icon: const Icon(Icons.search),
              label: const Text('Search'),
            ),
          ],
        ),
      ),
    );
  }
}
