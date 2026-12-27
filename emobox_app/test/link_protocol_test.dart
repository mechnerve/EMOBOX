// Bluetooth link logic under simulated radio conditions: small packets, lost packets,
// robot out of range, silent links, old and new robot firmware, fast sliders.
// The "robot" here sends exactly what the firmware sends (split or cut-off packets).
import 'dart:convert';
import 'dart:math';

import 'package:emobox_app/link_protocol.dart';
import 'package:flutter_test/flutter_test.dart';

/// Robot + radio between it and the app.
class SimLink {
  SimLink({required this.newFirmware, required this.mtu, this.lossPct = 0, int seed = 1}) : rng = Random(seed);
  final bool newFirmware; // 2.6.3+: splits long messages; older robots cut them off
  final int mtu;
  final double lossPct; // packets lost each way, %
  final Random rng;
  bool inRange = true;
  bool robotAnswers = true; // false: link looks open but the robot says nothing

  final FrameAssembler app = FrameAssembler();
  final LinkHealth health = LinkHealth();
  final AckIds ids = AckIds();
  DateTime now = DateTime(2026, 12, 27, 12);
  final List<MapEntry<DateTime, List<int>>> _toApp = [];
  int warnSeconds = 0, reopens = 0, acksSeen = 0, statesSeen = 0, badJson = 0, wholeMessages = 0;
  DateTime _nextState = DateTime(2026, 12, 27, 12, 0, 1);
  DateTime _lastT = DateTime(2026);

  bool _lost() => !inRange || rng.nextDouble() * 100 < lossPct;

  /// What the robot does with one message for the phone.
  void robotSends(String json) {
    if (!robotAnswers) return;
    final List<List<int>> packets;
    if (newFirmware) {
      packets = splitForPacket(json, mtu);
    } else {
      final b = utf8.encode(json);
      final room = mtu - 3;
      packets = [b.length <= room ? b : b.sublist(0, room)];
    }
    // Bluetooth keeps order: a message never overtakes the one before it
    var t = now.add(Duration(milliseconds: 30 + rng.nextInt(90)));
    if (t.isBefore(_lastT)) t = _lastT.add(const Duration(milliseconds: 8));
    for (final p in packets) {
      _lastT = t;
      if (!_lost()) _toApp.add(MapEntry(t, p));
      t = t.add(const Duration(milliseconds: 8));
    }
  }

  /// App sends one command (write with response: a lost write is reported to the app).
  void appSends(String cmd) {
    final id = ids.next();
    if (_lost()) {
      health.writeFailed(now);
      return;
    }
    health.sent(id, now);
    robotSends('{"t":"ack","id":$id}');
  }

  static const _cfg = '{"t":"cfg","name":"EMOBOX","col":"#33E0FF","size":100,"bright":85,"sleep":10,'
      '"idle":true,"boot":true,"auto":false,"notif":true,"nsec":8,"speed":2,"ota":1310720,"trim":[0,0,0,0]}';

  /// Advance simulated time, delivering packets and running the app's once-a-second check.
  void step(Duration d) {
    final end = now.add(d);
    while (now.isBefore(end)) {
      now = now.add(const Duration(milliseconds: 50));
      if (!now.isBefore(_nextState)) {
        robotSends('{"t":"state","bat":-1,"mode":"pet","mood":"happy","move":false,"up":${now.second},"fw":"2.6.3"}');
        _nextState = now.add(const Duration(seconds: 5));
      }
      while (_toApp.isNotEmpty && !_toApp.first.key.isAfter(now)) {
        final msg = app.add(_toApp.removeAt(0).value);
        if (msg == null) continue;
        wholeMessages++;
        Map<String, dynamic>? m;
        try {
          m = jsonDecode(msg) as Map<String, dynamic>;
        } catch (_) {
          badJson++;
        }
        if (m == null) continue;
        if (m['t'] == 'ack') {
          acksSeen++;
          health.acked((m['id'] as num).toInt(), now);
        } else {
          if (m['t'] == 'state') statesSeen++;
          health.received(now, isState: m['t'] == 'state');
        }
      }
      if (now.millisecond == 0) {
        final a = health.check(now);
        if (a != LinkAction.ok) warnSeconds++;
        if (a == LinkAction.reopen) {
          reopens++;
          // what BotLink does: a fresh link, fresh counters
          health.reset();
          app.reset();
          ids.reset();
          robotSends(_cfg);
        }
      }
    }
  }

  /// A slider dragged for [seconds]: ~12 commands a second.
  void slider(int seconds) {
    for (var i = 0; i < seconds * 12; i++) {
      appSends('{"c":"look","x":0.1,"y":0.2}');
      step(const Duration(milliseconds: 83));
    }
  }
}

void main() {
  group('FrameAssembler', () {
    test('whole messages pass straight through', () {
      final a = FrameAssembler();
      expect(a.add(utf8.encode('{"t":"ack","id":5}')), '{"t":"ack","id":5}');
    });

    test('long message split for every packet size comes back identical', () {
      final msg = '{"t":"cfg","name":"${'x' * 180}"}';
      for (final mtu in [23, 24, 50, 100, 185, 247, 517]) {
        final a = FrameAssembler();
        String? out;
        final parts = splitForPacket(msg, mtu);
        for (final p in parts) {
          expect(p.length, lessThanOrEqualTo(mtu > 23 ? mtu - 3 : 20), reason: 'mtu $mtu');
          out = a.add(p) ?? out;
        }
        expect(out, msg, reason: 'mtu $mtu');
      }
    });

    test('a lost piece gives one bad message, the next message is fine', () {
      final a = FrameAssembler();
      final parts = splitForPacket('{"t":"cfg","name":"${'y' * 100}"}', 23);
      String? broken;
      for (var i = 0; i < parts.length; i++) {
        if (i == 0) continue; // the piece with the start of the message is lost
        broken = a.add(parts[i]) ?? broken;
      }
      expect(() => jsonDecode(broken!), throwsFormatException);
      expect(a.add(utf8.encode('{"t":"ack","id":9}')), '{"t":"ack","id":9}');
    });

    test('a whole message in the middle of a split one starts over cleanly', () {
      final a = FrameAssembler();
      final parts = splitForPacket('{"t":"cfg","name":"${'z' * 60}"}', 23);
      a.add(parts[0]);
      expect(a.add(utf8.encode('{"t":"ack","id":3}')), '{"t":"ack","id":3}');
      String? out;
      for (final p in parts) {
        out = a.add(p) ?? out;
      }
      expect(jsonDecode(out!)['t'], 'cfg');
    });

    test('endless garbage pieces never grow without limit', () {
      final a = FrameAssembler();
      for (var i = 0; i < 1000; i++) {
        a.add([0x02, ...List.filled(19, 65)]);
      }
      expect(a.add(utf8.encode('{"t":"ack","id":1}')), '{"t":"ack","id":1}');
    });
  });

  group('AckIds', () {
    test('receipt for every id fits in the smallest packet (20 bytes)', () {
      final ids = AckIds();
      for (var i = 0; i < 1000; i++) {
        final id = ids.next();
        expect(id, inInclusiveRange(1, 99));
        expect(utf8.encode('{"t":"ack","id":$id}').length, lessThanOrEqualTo(20));
      }
    });
  });

  group('link in different conditions', () {
    test('new robot, smallest packets (the bug): no warning, every receipt read', () {
      final l = SimLink(newFirmware: true, mtu: 23);
      l.step(const Duration(seconds: 3));
      l.slider(20);
      l.step(const Duration(seconds: 10));
      expect(l.warnSeconds, 0);
      expect(l.reopens, 0);
      expect(l.acksSeen, 240);
      expect(l.badJson, 0);
      expect(l.statesSeen, greaterThan(4));
    });

    test('old robot (2.6.2), smallest packets: receipts still fit thanks to ids 1..99, no reconnect loop', () {
      final l = SimLink(newFirmware: false, mtu: 23);
      l.slider(20);
      for (var i = 0; i < 30; i++) {
        l.appSends('{"c":"mood","v":"happy"}');
        l.step(const Duration(seconds: 2));
      }
      expect(l.warnSeconds, 0);
      expect(l.reopens, 0, reason: 'cut-off state messages must not look like a dead link');
      expect(l.acksSeen, 270);
    });

    test('big packets, normal phone', () {
      final l = SimLink(newFirmware: true, mtu: 247);
      l.slider(30);
      l.step(const Duration(seconds: 20));
      expect(l.warnSeconds, 0);
      expect(l.reopens, 0);
      expect(l.badJson, 0);
    });

    // the bug that started this: lots of receipts confirmed, one late one must not count
  test('a late receipt for an old command does not hide newer confirmed ones', () {
    final h = LinkHealth();
    final t0 = DateTime(2026);
    h.sent(1, t0);
    h.sent(2, t0.add(const Duration(milliseconds: 100)));
    h.acked(2, t0.add(const Duration(milliseconds: 200)));
    expect(h.check(t0.add(const Duration(seconds: 5))), LinkAction.ok);
    h.sent(3, t0.add(const Duration(seconds: 6)));
    h.sent(4, t0.add(const Duration(seconds: 6)));
    expect(h.check(t0.add(const Duration(seconds: 10))), LinkAction.warn);
    h.acked(4, t0.add(const Duration(seconds: 11)));
    expect(h.check(t0.add(const Duration(seconds: 11))), LinkAction.ok);
  });

  test('3% of packets lost each way (far away / busy radio): no false alarm', () {
      final l = SimLink(newFirmware: true, mtu: 185, lossPct: 3, seed: 42);
      l.slider(60);
      for (var i = 0; i < 60; i++) {
        l.appSends('{"c":"mood","v":"happy"}');
        l.step(const Duration(seconds: 1));
      }
      expect(l.reopens, 0);
      expect(l.warnSeconds, lessThanOrEqualTo(3), reason: 'a lone lost receipt must not show the warning');
    });

    test('robot carried out of range: warning within seconds, link reopened, clears on return', () {
      final l = SimLink(newFirmware: true, mtu: 247);
      l.slider(3);
      expect(l.warnSeconds, 0);
      l.inRange = false;
      for (var i = 0; i < 8; i++) {
        l.appSends('{"c":"mood","v":"happy"}');
        l.step(const Duration(seconds: 1));
      }
      expect(l.warnSeconds, greaterThan(0));
      expect(l.reopens, greaterThan(0));
      l.inRange = true;
      final w = l.warnSeconds;
      final r = l.reopens;
      l.slider(5);
      l.step(const Duration(seconds: 5));
      expect(l.warnSeconds - w, lessThanOrEqualTo(1), reason: 'warning gone once the robot answers again');
      expect(l.reopens, r, reason: 'no more reconnects once it answers');
      expect(l.health.check(l.now), LinkAction.ok);
    });

    test('link open but robot silent (stuck connection): reopened even with no commands sent', () {
      final l = SimLink(newFirmware: true, mtu: 247);
      l.step(const Duration(seconds: 12));
      expect(l.statesSeen, greaterThan(1));
      l.robotAnswers = false;
      l.step(const Duration(seconds: 25));
      expect(l.reopens, greaterThan(0));
    });

    test('idle for 10 minutes: no warnings, no reconnects', () {
      final l = SimLink(newFirmware: true, mtu: 247, lossPct: 1, seed: 7);
      l.step(const Duration(minutes: 10));
      expect(l.warnSeconds, 0);
      expect(l.reopens, 0);
    });
  });
}
