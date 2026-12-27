// EMOBOX app - Bluetooth link to the robot (flutter_blue_plus 2.x)
//
// * Commands are small JSON objects with "c" = command name (see README).
// * Every command carries an "id"; firmware 2.0+ answers with {"t":"ack","id":..}
//   so the app knows it arrived. Missing receipts show a "link problem" banner.
// * If the robot drops out while the app is open, the app keeps trying to
//   reconnect on its own and the screen stays where it is.
// * Sliders use sendLive(): at most ~12 updates per second, always ending on the
//   final value, so dragging feels instant without flooding the robot.
// * 2.5.1: long robot messages arrive in pieces (firmware 2.6.3+) and are joined here;
//   one lost receipt no longer shows a warning (two in a row do), and a link that stops
//   answering is reopened by itself. See link_protocol.dart.
import 'dart:async';
import 'dart:convert';
import 'dart:io' show Platform;
import 'dart:typed_data';

import 'package:flutter/foundation.dart';
import 'package:flutter_blue_plus/flutter_blue_plus.dart';
import 'package:permission_handler/permission_handler.dart';
import 'package:shared_preferences/shared_preferences.dart';

import 'link_protocol.dart';
import 'notif_forwarder.dart';
import 'ota_transfer.dart';

enum LinkStatus { offline, connecting, connected, reconnecting }

class BotLink extends ChangeNotifier {
  BotLink._();
  static final BotLink instance = BotLink._();

  static final Guid serviceUuid = Guid('6e7b0001-5d1e-4c6a-9a43-454d4f424f58');
  static final Guid cmdUuid = Guid('6e7b0002-5d1e-4c6a-9a43-454d4f424f58');
  static final Guid stateUuid = Guid('6e7b0003-5d1e-4c6a-9a43-454d4f424f58');
  static final Guid otaUuid = Guid('6e7b0004-5d1e-4c6a-9a43-454d4f424f58'); // firmware 2.2+

  BluetoothDevice? device;
  BluetoothCharacteristic? _cmd;
  BluetoothCharacteristic? _ota; // null on robots older than firmware 2.2
  LinkStatus status = LinkStatus.offline;
  String? error;

  /// Latest robot state: mode, mood, move, fw, up
  Map<String, dynamic> state = {};

  /// Counts state messages (lets the updater wait for a fresh one after a restart).
  int stateSeq = 0;

  /// Latest robot settings: name, col, size, bright, sleep, idle, auto, notif, nsec, speed, trim
  Map<String, dynamic> cfg = {};
  Map<String, dynamic> clk = {}; // clock screen options (firmware 2.1+)

  /// Leg check state (firmware 2.6+): rev = servo reversed flags, ok = passed
  Map<String, dynamic> legs = {};
  bool get hasLegCheck => legs.isNotEmpty;
  bool get legsOk => legs['ok'] == true;
  List<int> get legRev => ((legs['rev'] as List?) ?? const [0, 0, 0, 0]).map((e) => (e as num).toInt()).toList();

  /// true when the last commands were not confirmed by the robot
  bool linkProblem = false;

  final _events = StreamController<Map<String, dynamic>>.broadcast();
  final _otaEvents = StreamController<Map<String, dynamic>>.broadcast();

  /// Firmware-update answers from the robot ({"t":"ota",...}).
  Stream<Map<String, dynamic>> get otaEvents => _otaEvents.stream;

  /// The robot can take a firmware update over Bluetooth.
  bool get canUpdateOverBluetooth => connected && _ota != null && ((cfg['ota'] as num?) ?? 0) > 0;

  /// Size of the robot's spare firmware slot (0 = needs a USB flash first).
  int get otaSlot => ((cfg['ota'] as num?) ?? 0).toInt();

  /// The robot has the update channel at all (firmware 2.2+).
  bool get hasOtaChannel => _ota != null;

  /// One-off events from the robot, e.g. {"e":"rps","bot":"rock","res":"win"}
  Stream<Map<String, dynamic>> get events => _events.stream;

  StreamSubscription<BluetoothConnectionState>? _connSub;
  Future<void> _writeChain = Future.value();
  bool _wantConnected = false; // user wants to be connected (reconnect if dropped)
  Timer? _retry;
  int _retryCount = 0;
  final AckIds _ids = AckIds();
  final FrameAssembler _frames = FrameAssembler();
  final LinkHealth _health = LinkHealth();
  Timer? _healthTimer;
  bool _reopening = false;
  final Map<String, Map<String, dynamic>> _liveLatest = {};
  final Map<String, Timer> _liveTimers = {};
  final Map<String, DateTime> _liveLastSent = {};

  bool get connected => status == LinkStatus.connected && _cmd != null;
  bool get hasRobot => status != LinkStatus.offline; // connected or getting there
  String get robotName => (cfg['name'] as String?) ?? device?.platformName ?? 'EMOBOX';
  String get firmware => (state['fw'] ?? '').toString();
  bool get _robotSendsAcks {
    final major = int.tryParse(firmware.split('.').first) ?? 0;
    return major >= 2;
  }

  void _set(LinkStatus s) {
    status = s;
    notifyListeners();
  }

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
    try {
      await FlutterBluePlus.startScan(withServices: [serviceUuid], timeout: const Duration(seconds: 12));
    } catch (e) {
      error = 'Could not search for robots: $e';
      notifyListeners();
    }
  }

  Future<void> stopScan() async {
    try {
      await FlutterBluePlus.stopScan();
    } catch (_) {}
  }

  Future<String?> lastDeviceId() async => (await SharedPreferences.getInstance()).getString('last_bot');

  // --------------------------------------------------------------- connecting
  Future<void> connect(BluetoothDevice d) async {
    if (status == LinkStatus.connecting) return;
    _wantConnected = true;
    _retry?.cancel();
    _retryCount = 0;
    device = d;
    error = null;
    _set(LinkStatus.connecting);
    await stopScan();
    var ok = await _open(d);
    if (!ok && _wantConnected) {
      // Android often fails the first try with a stale radio state (error 133 or a timeout)
      // although the robot is right there: one quiet second try fixes most of these
      await Future.delayed(const Duration(milliseconds: 1200));
      if (_wantConnected) ok = await _open(d);
    }
    if (!ok) {
      _wantConnected = false;
      _set(LinkStatus.offline);
    }
  }

  /// Opens the link. Returns true when ready.
  Future<bool> _open(BluetoothDevice d) async {
    try {
      await d.connect(license: License.nonprofit, timeout: const Duration(seconds: 15));
      final services = await d.discoverServices();
      final svc = services.firstWhere((s) => s.uuid == serviceUuid,
          orElse: () => throw Exception('This is not an EMOBOX (service not found).'));
      final cmd = svc.characteristics.firstWhere((c) => c.uuid == cmdUuid);
      final st = svc.characteristics.firstWhere((c) => c.uuid == stateUuid);
      BluetoothCharacteristic? ota;
      for (final c in svc.characteristics) {
        if (c.uuid == otaUuid) ota = c;
      }

      if (Platform.isAndroid) await _askBigPackets(d);
      _frames.reset();
      _health.reset();
      _ids.reset();
      final valSub = st.onValueReceived.listen(_onData);
      d.cancelWhenDisconnected(valSub);
      await st.setNotifyValue(true);

      _cmd = cmd;
      _ota = ota;
      linkProblem = false;
      await _connSub?.cancel();
      _connSub = d.connectionState.listen(_onConnectionState);
      _set(LinkStatus.connected);
      _retryCount = 0;
      _healthTimer?.cancel();
      _healthTimer = Timer.periodic(const Duration(seconds: 1), (_) => _checkHealth());

      final prefs = await SharedPreferences.getInstance();
      await prefs.setString('last_bot', d.remoteId.str);
      // let the Android background service link to this robot too (notifications while app is closed)
      await NotifForwarder.instance.setRobotAddress(d.remoteId.str);
      await syncTime();
      await send({'c': 'get'});
      return true;
    } catch (e) {
      error = _friendly(e);
      _cmd = null;
      try {
        await d.disconnect();
      } catch (_) {}
      notifyListeners();
      return false;
    }
  }

  /// Big packets (247). The first request can fail when the background notification
  /// service is talking to the robot at the same moment: then try once more.
  Future<void> _askBigPackets(BluetoothDevice d) async {
    for (var i = 0; i < 2 && d.mtuNow < 247; i++) {
      try {
        await d.requestMtu(247, timeout: 4);
      } catch (_) {/* robots 2.6.3+ ask by themselves; older ones split long writes */}
      if (d.mtuNow >= 100) break;
      await Future.delayed(const Duration(milliseconds: 700));
    }
  }

  void _checkHealth() {
    if (!connected || !_robotSendsAcks) return;
    final a = _health.check(DateTime.now());
    final problem = a != LinkAction.ok;
    if (problem != linkProblem) {
      linkProblem = problem;
      notifyListeners();
    }
    if (a == LinkAction.reopen) _reopen();
  }

  /// The link looks open but the robot stopped answering: close it and let the
  /// automatic reconnect open a fresh one.
  Future<void> _reopen() async {
    final d = device;
    if (_reopening || d == null || !_wantConnected) return;
    _reopening = true;
    debugPrint('EMOBOX: robot not answering - reopening the link');
    try {
      await d.disconnect();          // -> _onConnectionState -> reconnect
    } catch (_) {}
    _reopening = false;
  }

  void _onConnectionState(BluetoothConnectionState s) {
    if (s != BluetoothConnectionState.disconnected) return;
    _healthTimer?.cancel();
    _cmd = null;
    _ota = null;
    _clearAcks();
    if (_wantConnected) {
      _set(LinkStatus.reconnecting);
      _scheduleRetry();
    } else {
      _set(LinkStatus.offline);
    }
  }

  void _scheduleRetry() {
    _retry?.cancel();
    final d = device;
    if (d == null || !_wantConnected) return;
    // 1 s, 2 s, 4 s ... then every 8 s
    final wait = Duration(seconds: [1, 2, 4, 8][_retryCount.clamp(0, 3)]);
    _retryCount++;
    _retry = Timer(wait, () async {
      if (!_wantConnected || status == LinkStatus.connected) return;
      final ok = await _open(d);
      if (!ok && _wantConnected) _scheduleRetry();
    });
  }

  Future<void> disconnect() async {
    _wantConnected = false;
    _retry?.cancel();
    _healthTimer?.cancel();
    final d = device;
    _cmd = null;
    _clearAcks();
    _set(LinkStatus.offline);
    try {
      await d?.disconnect();
    } catch (_) {}
  }

  Future<void> forget() async {
    (await SharedPreferences.getInstance()).remove('last_bot');
    await NotifForwarder.instance.setRobotAddress('');
    await disconnect();
    device = null;
    state = {};
    cfg = {};
    clk = {};
    legs = {};
    notifyListeners();
  }

  String _friendly(Object e) {
    final s = e.toString();
    if (s.contains('Timed out') || s.contains('timeout')) return 'The robot did not answer. Is it switched on and close by?';
    if (s.contains('not an EMOBOX')) return 'That device is not an EMOBOX.';
    return 'Could not connect ($s)';
  }

  // ------------------------------------------------------------------ sending
  /// Biggest JSON message the robot can take in one go.
  int get maxPayload => 240;

  /// Sends one command. Never throws; a failure shows the link-problem banner.
  Future<void> send(Map<String, dynamic> msg) {
    final c = _cmd;
    if (c == null) return Future.value();
    final id = _ids.next();
    final withId = {...msg, 'id': id};
    final bytes = utf8.encode(jsonEncode(withId));
    if (bytes.length > 500) {
      debugPrint('EMOBOX: message too long (${bytes.length}), not sent');
      return Future.value();
    }
    // If the packet size is still small (the link may have been opened by the
    // background notification service), use a "long write": the robot accepts
    // up to 512 bytes that way. Never silently drop a command.
    final long = bytes.length > (device?.mtuNow ?? 23) - 3;
    _writeChain = _writeChain.then((_) async {
      try {
        await c.write(bytes, allowLongWrite: long).timeout(const Duration(seconds: 6));
        if (_robotSendsAcks) {
          _health.sent(id, DateTime.now());
        } else if (linkProblem) {
          linkProblem = false;
          notifyListeners();
        }
      } catch (e) {
        debugPrint('EMOBOX write failed: $e');
        _health.writeFailed();
        _checkHealth();
      }
    });
    return _writeChain;
  }

  /// For sliders and drag pads: sends at most every 80 ms per [key], and always
  /// sends the last value when the finger stops.
  void sendLive(String key, Map<String, dynamic> msg) {
    _liveLatest[key] = msg;
    if (_liveTimers[key]?.isActive ?? false) return;
    final last = _liveLastSent[key];
    final since = last == null ? 1000 : DateTime.now().difference(last).inMilliseconds;
    if (since >= 80) {
      _flushLive(key);
    } else {
      _liveTimers[key] = Timer(Duration(milliseconds: 80 - since), () => _flushLive(key));
    }
  }

  void _flushLive(String key) {
    final m = _liveLatest.remove(key);
    if (m == null) return;
    _liveLastSent[key] = DateTime.now();
    send(m);
  }

  void _clearAcks() {
    _health.reset();
    if (linkProblem) {
      linkProblem = false;
      notifyListeners();
    }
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

  /// Clock screen options. Updated here straight away so the preview follows the
  /// finger; the robot echoes the saved values back.
  Future<void> clockSetting(Map<String, dynamic> kv) {
    clk = {...clk, ...kv}..remove('show');
    notifyListeners();
    return send({'c': 'clock', ...kv});
  }

  // ---------------------------------------------------------------- receiving
  void _onData(List<int> value) {
    final whole = _frames.add(value);   // pieces of a long message are joined first
    if (whole == null) return;
    try {
      final m = jsonDecode(whole) as Map<String, dynamic>;
      final now = DateTime.now();
      switch (m['t']) {
        case 'ack':
          _health.acked((m['id'] as num?)?.toInt() ?? -1, now);
          if (linkProblem && !_health.problem) {
            linkProblem = false;
            notifyListeners();
          }
          return; // nothing else changed
        case 'state':
          _health.received(now, isState: true);
          state = m;
          stateSeq++;
          break;
        case 'cfg':
          _health.received(now);
          cfg = m;
          break;
        case 'clk':
          clk = m;
          break;
        case 'legs':
          legs = m;
          break;
        case 'ota':
          _otaEvents.add(m);
          return;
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


/// Connects the firmware-update transfer (ota_transfer.dart) to the live link.
class BotOtaPort implements OtaPort {
  BotOtaPort(this.link);
  final BotLink link;

  BluetoothCharacteristic get _c {
    final c = link._ota;
    if (c == null || !link.connected) throw Exception('robot disconnected');
    return c;
  }

  @override
  int get payload {
    final mtu = link.device?.mtuNow ?? 23;
    return ((mtu - 3).clamp(20, 244)) - 4; // 4 bytes are the offset
  }

  @override
  bool get canWriteNoResponse => link._ota?.properties.writeWithoutResponse ?? false;

  @override
  Future<void> writePacket(Uint8List packet, {required bool noResponse}) =>
      _c.write(packet, withoutResponse: noResponse, timeout: 10);

  @override
  Future<void> command(Map<String, dynamic> msg) => link.send(msg);

  @override
  Stream<Map<String, dynamic>> get events => link.otaEvents;
}
