// EMOBOX app - Bluetooth link to the robot (flutter_blue_plus 2.x)
// Commands are small JSON objects with "c" = command name (see firmware README).
import 'dart:async';
import 'dart:convert';
import 'dart:io' show Platform;

import 'package:flutter/foundation.dart';
import 'package:flutter_blue_plus/flutter_blue_plus.dart';
import 'package:permission_handler/permission_handler.dart';
import 'package:shared_preferences/shared_preferences.dart';
import 'notif_forwarder.dart';

class BotLink extends ChangeNotifier {
  BotLink._();
  static final BotLink instance = BotLink._();

  static final Guid serviceUuid = Guid('6e7b0001-5d1e-4c6a-9a43-454d4f424f58');
  static final Guid cmdUuid = Guid('6e7b0002-5d1e-4c6a-9a43-454d4f424f58');
  static final Guid stateUuid = Guid('6e7b0003-5d1e-4c6a-9a43-454d4f424f58');

  BluetoothDevice? device;
  BluetoothCharacteristic? _cmd;
  bool connecting = false;
  String? error;

  /// Latest robot state: bat, mv, mode, mood, move, fw
  Map<String, dynamic> state = {};

  /// Latest robot settings: name, col, size, bright, sleep, idle, auto, notif, nsec, speed, trim
  Map<String, dynamic> cfg = {};

  final _events = StreamController<Map<String, dynamic>>.broadcast();

  /// One-off events from the robot, e.g. {"e":"rps","bot":"rock","res":"win"}
  Stream<Map<String, dynamic>> get events => _events.stream;

  StreamSubscription<BluetoothConnectionState>? _connSub;
  Future<void> _writeChain = Future.value();

  bool get connected => _cmd != null && (device?.isConnected ?? false);
  String get robotName => (cfg['name'] as String?) ?? device?.platformName ?? 'EMOBOX';

  // ---------------------------------------------------------------- permissions
  Future<bool> ensurePermissions() async {
    if (!Platform.isAndroid) return true; // iPhone asks by itself on first use
    final res = await [
      Permission.bluetoothScan,
      Permission.bluetoothConnect,
      Permission.locationWhenInUse, // only needed on Android 11 and older
    ].request();
    final scanOk = res[Permission.bluetoothScan]?.isGranted ?? false;
    final connOk = res[Permission.bluetoothConnect]?.isGranted ?? false;
    final locOk = res[Permission.locationWhenInUse]?.isGranted ?? false;
    return (scanOk && connOk) || locOk;
  }

  // ----------------------------------------------------------------- scanning
  Future<void> startScan() async {
    error = null;
    if (!await ensurePermissions()) {
      error = 'Bluetooth permission was not given. Allow it in phone Settings > Apps > EMOBOX.';
      notifyListeners();
      return;
    }
    if (Platform.isAndroid && FlutterBluePlus.adapterStateNow != BluetoothAdapterState.on) {
      try {
        await FlutterBluePlus.turnOn();
      } catch (_) {}
    }
    await FlutterBluePlus.startScan(withServices: [serviceUuid], timeout: const Duration(seconds: 12));
  }

  Future<void> stopScan() => FlutterBluePlus.stopScan();

  Future<String?> lastDeviceId() async => (await SharedPreferences.getInstance()).getString('last_bot');

  // --------------------------------------------------------------- connecting
  Future<void> connect(BluetoothDevice d) async {
    if (connecting) return;
    connecting = true;
    error = null;
    notifyListeners();
    try {
      await stopScan();
      await d.connect(license: License.nonprofit, timeout: const Duration(seconds: 15));
      final services = await d.discoverServices();
      final svc = services.firstWhere((s) => s.uuid == serviceUuid,
          orElse: () => throw Exception('This is not an EMOBOX (service not found).'));
      final cmd = svc.characteristics.firstWhere((c) => c.uuid == cmdUuid);
      final st = svc.characteristics.firstWhere((c) => c.uuid == stateUuid);

      if (Platform.isAndroid && d.mtuNow < 100) {
        try {
          await d.requestMtu(247);
        } catch (_) {/* long writes still work */}
      }
      final valSub = st.onValueReceived.listen(_onData);
      d.cancelWhenDisconnected(valSub);
      await st.setNotifyValue(true);

      device = d;
      _cmd = cmd;
      await _connSub?.cancel();
      _connSub = d.connectionState.listen((s) {
        if (s == BluetoothConnectionState.disconnected) {
          _cmd = null;
          notifyListeners();
        }
      });
      (await SharedPreferences.getInstance()).setString('last_bot', d.remoteId.str);
      // let the Android background service link to this robot too (notifications while app is closed)
      await NotifForwarder.instance.setRobotAddress(d.remoteId.str);
      await syncTime();
      await send({'c': 'get'});
    } catch (e) {
      error = 'Could not connect: $e';
      _cmd = null;
      try {
        await d.disconnect();
      } catch (_) {}
    } finally {
      connecting = false;
      notifyListeners();
    }
  }

  Future<void> disconnect() async {
    final d = device;
    _cmd = null;
    notifyListeners();
    await d?.disconnect();
  }

  Future<void> forget() async {
    (await SharedPreferences.getInstance()).remove('last_bot');
    await NotifForwarder.instance.setRobotAddress('');
    await disconnect();
    device = null;
    notifyListeners();
  }

  // ------------------------------------------------------------------ sending
  /// Biggest JSON message the robot can take in one go.
  int get maxPayload => 240;   // long writes handle anything up to 512 bytes

  /// false if the last command could not be delivered to the robot
  bool lastSendOk = true;

  Future<void> send(Map<String, dynamic> msg) {
    final c = _cmd;
    if (c == null) return Future.value();
    final bytes = utf8.encode(jsonEncode(msg));
    if (bytes.length > 500) {
      debugPrint('EMOBOX: message too long (${bytes.length}), not sent');
      return Future.value();
    }
    // If the packet size is still small (the link may have been opened by the
    // background notification service), send it as a "long write": the robot
    // accepts up to 512 bytes that way. Never silently drop a command.
    final long = bytes.length > (device?.mtuNow ?? 23) - 3;
    // one write at a time, in order
    _writeChain = _writeChain
        .then((_) => c.write(bytes, allowLongWrite: long))
        .timeout(const Duration(seconds: 6))
        .then((_) {
      lastSendOk = true;
    }).catchError((Object e) {
      lastSendOk = false;
      debugPrint('EMOBOX write failed: $e');
      notifyListeners();
    });
    return _writeChain;
  }

  Future<void> syncTime() {
    final now = DateTime.now();
    return send({'c': 'time', 't': now.millisecondsSinceEpoch ~/ 1000, 'tz': now.timeZoneOffset.inMinutes});
  }

  // shortcuts used by the screens
  Future<void> mood(String m, {int ms = 0}) => send({'c': 'mood', 'v': m, if (ms > 0) 'ms': ms});
  Future<void> mode(String m) => send({'c': 'mode', 'v': m});
  Future<void> move(String m, {int steps = 4}) => send({'c': 'move', 'v': m, 'n': steps});
  Future<void> eyes({String? color, int? size, int? bright}) => send({
        'c': 'eyes',
        if (color != null) 'col': color,
        if (size != null) 'size': size,
        if (bright != null) 'bright': bright,
      });
  Future<void> setting(Map<String, dynamic> kv) => send({'c': 'set', ...kv});

  // ---------------------------------------------------------------- receiving
  void _onData(List<int> value) {
    try {
      final m = jsonDecode(utf8.decode(value, allowMalformed: true)) as Map<String, dynamic>;
      switch (m['t']) {
        case 'state':
          state = m;
          break;
        case 'cfg':
          cfg = m;
          break;
        case 'ev':
          _events.add(m);
          break;
      }
      notifyListeners();
    } catch (e) {
      debugPrint('EMOBOX: bad message from robot: $e');
    }
  }
}
