// Tests for the robot firmware update transfer, against a simulated robot that
// follows the same rules as EMOBOX_Firmware/ota.h (4 KB steps, gap = resend).
import 'dart:async';
import 'dart:math';
import 'dart:typed_data';

import 'package:emobox_app/ota_transfer.dart';
import 'package:flutter_test/flutter_test.dart';

Uint8List makeImage(int n, {String version = '2.2.0', int chip = 5, int seed = 1}) {
  final r = Random(seed);
  final b = Uint8List(n);
  for (var i = 0; i < n; i++) {
    b[i] = r.nextInt(256);
  }
  b[0] = 0xE9;
  b[12] = chip & 0xFF;
  b[13] = (chip >> 8) & 0xFF;
  final m = 'EMOBOX-FW:$version'.codeUnits;
  b.setRange(500, 500 + m.length, m);
  b[500 + m.length] = 0;
  return b;
}

/// A robot in software: same answers as the real firmware.
class FakeRobot implements OtaPort {
  FakeRobot({
    this.payload = 240,
    this.lossPct = 0,
    this.dupPct = 0,
    this.writeFailPct = 0,
    this.noResponseBroken = false,
    this.slot = 0x140000,
    this.silent = false,
    this.seed = 7,
  }) : _r = Random(seed);

  @override
  final int payload;
  final int lossPct, dupPct, writeFailPct, slot, seed;
  final bool noResponseBroken, silent;
  final Random _r;
  final _out = StreamController<Map<String, dynamic>>.broadcast();
  final List<Map<String, dynamic>> commands = [];
  final BytesBuilder flash = BytesBuilder();
  int total = 0, crcWant = 0, rxOff = 0, lastAck = 0;
  bool active = false, done = false, gap = false;
  int gapAt = -1;
  int gapAckedAt = -1; // same rule as the firmware: one gap answer per stuck position
  int noRespWrites = 0, respWrites = 0;

  @override
  bool get canWriteNoResponse => true;
  @override
  Stream<Map<String, dynamic>> get events => _out.stream;

  void _say(Map<String, dynamic> m) => scheduleMicrotask(() => _out.add({'t': 'ota', ...m}));

  @override
  Future<void> command(Map<String, dynamic> msg) async {
    commands.add(msg);
    if (silent) return;
    switch (msg['c']) {
      case 'ota_begin':
        final size = msg['size'] as int;
        if (size > slot) {
          _say({'s': 'error', 'msg': 'file size does not fit the update slot'});
          return;
        }
        total = size;
        crcWant = msg['crc'] as int;
        rxOff = 0;
        lastAck = 0;
        gapAckedAt = -1;
        flash.clear();
        active = true;
        _say({'s': 'ready', 'ok': 0});
      case 'ota_status':
        _say({'ok': flash.length});
      case 'ota_end':
        final img = flash.toBytes();
        if (img.length != total) {
          _say({'s': 'error', 'msg': 'not all data received'});
        } else if (crc32(img) != crcWant) {
          _say({'s': 'error', 'msg': 'checksum wrong'});
        } else {
          done = true;
          _say({'s': 'done', 'ok': total});
        }
        active = false;
      case 'ota_abort':
        active = false;
    }
  }

  @override
  Future<void> writePacket(Uint8List p, {required bool noResponse}) async {
    if (noResponse) {
      noRespWrites++;
      if (noResponseBroken) throw Exception('GATT_BUSY');
    } else {
      respWrites++;
    }
    if (_r.nextInt(100) < writeFailPct) throw Exception('write failed');
    await Future<void>.delayed(Duration.zero);
    if (_r.nextInt(100) < lossPct) return; // lost on the air
    _receive(p);
    if (_r.nextInt(100) < dupPct) _receive(p);
  }

  void _receive(Uint8List p) {
    if (!active || p.length < 5) return;
    final off = p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24);
    if (off != rxOff) {
      if (off > rxOff && rxOff != gapAckedAt) {
        if (gapAt < 0) gapAt = off;
        gap = true;
      }
      _maybeAck();
      return;
    }
    flash.add(p.sublist(4));
    rxOff += p.length - 4;
    _maybeAck();
  }

  void _maybeAck() {
    final w = flash.length;
    if (gap || (w > lastAck && (w - lastAck >= 4096 || w == total))) {
      final msg = <String, dynamic>{'ok': w};
      if (gap) {
        msg['gap'] = gapAt;
        gapAckedAt = w;
      }
      gap = false;
      gapAt = -1;
      lastAck = w;
      _say(msg);
    }
  }
}

void main() {
  const fast = Duration(milliseconds: 300);

  test('CRC-32 matches the standard check value', () {
    expect(crc32('123456789'.codeUnits), 0xCBF43926);
  });

  test('version compare', () {
    expect(compareVersions('2.2.0', '2.1.9'), 1);
    expect(compareVersions('2.10.0', '2.9.0'), 1);
    expect(compareVersions('2.1.0', '2.1.0'), 0);
    expect(compareVersions('2.0.0', '2.1.0'), -1);
  });

  group('firmware file checks', () {
    test('good EMOBOX firmware passes and its version is read', () {
      final info = checkFirmware(makeImage(300000), maxSize: 0x140000, expectVersion: '2.2.0');
      expect(info.version, '2.2.0');
    });
    test('not ESP32 firmware is refused', () {
      final b = makeImage(300000)..[0] = 0x50;
      expect(() => checkFirmware(b), throwsA(isA<OtaException>()));
    });
    test('firmware for another chip is refused', () {
      expect(() => checkFirmware(makeImage(300000, chip: 9)), throwsA(isA<OtaException>()));
    });
    test('other ESP32-C3 firmware (no EMOBOX marker) is refused', () {
      final b = makeImage(300000);
      b.setRange(500, 510, List.filled(10, 0x41));
      expect(() => checkFirmware(b), throwsA(isA<OtaException>()));
    });
    test('too big for the update slot is refused', () {
      expect(() => checkFirmware(makeImage(0x140001), maxSize: 0x140000), throwsA(isA<OtaException>()));
    });
    test('version different from the release is refused', () {
      expect(() => checkFirmware(makeImage(300000, version: '2.1.0'), expectVersion: '2.2.0'),
          throwsA(isA<OtaException>()));
    });
  });

  group('transfer', () {
    test('clean transfer: robot gets an exact copy, progress goes 0 -> 100 %', () async {
      final img = makeImage(612345);
      final bot = FakeRobot();
      final seen = <int>[];
      await OtaTransfer(bot, img, onProgress: (s, t) => seen.add(s)).run();
      expect(bot.done, isTrue);
      expect(bot.flash.toBytes(), img);
      expect(seen.first, 0);
      expect(seen.last, img.length);
      for (var i = 1; i < seen.length; i++) {
        expect(seen[i] >= seen[i - 1], isTrue);
      }
    });

    test('5 % lost + 5 % doubled packets: still an exact copy', () async {
      final img = makeImage(300000, seed: 3);
      final bot = FakeRobot(lossPct: 5, dupPct: 5);
      final t = OtaTransfer(bot, img, ackTimeout: fast);
      await t.run();
      expect(bot.done, isTrue);
      expect(bot.flash.toBytes(), img);
      expect(t.resent, greaterThan(0));
    });

    test('smallest Bluetooth packets (20 bytes) work', () async {
      final img = makeImage(40000, seed: 4);
      final bot = FakeRobot(payload: 16);
      await OtaTransfer(bot, img).run();
      expect(bot.flash.toBytes(), img);
    });

    test('phone that refuses fast writes switches to confirmed writes', () async {
      final img = makeImage(50000, seed: 5);
      final bot = FakeRobot(noResponseBroken: true);
      await OtaTransfer(bot, img).run();
      expect(bot.flash.toBytes(), img);
      expect(bot.respWrites, greaterThan(0));
    });

    test('10 % loss on a big file still finishes (stale answers ignored)', () async {
      final img = makeImage(700000, seed: 11);
      final bot = FakeRobot(lossPct: 10, dupPct: 10, seed: 12);
      await OtaTransfer(bot, img, ackTimeout: fast).run();
      expect(bot.flash.toBytes(), img);
    });

    test('occasional write errors are retried', () async {
      final img = makeImage(80000, seed: 6);
      final bot = FakeRobot(writeFailPct: 4);
      await OtaTransfer(bot, img, ackTimeout: fast).run();
      expect(bot.flash.toBytes(), img);
    });

    test('robot without room for the file: clear error, nothing sent', () async {
      final bot = FakeRobot(slot: 1000);
      await expectLater(OtaTransfer(bot, makeImage(300000)).run(),
          throwsA(isA<OtaException>().having((e) => e.message, 'message', contains('fit'))));
      expect(bot.flash.length, 0);
    });

    test('robot that never answers: gives up with a clear message', () async {
      final bot = FakeRobot(silent: true);
      await expectLater(OtaTransfer(bot, makeImage(10000), beginTimeout: fast).run(),
          throwsA(isA<OtaException>().having((e) => e.message, 'message', contains('did not answer'))));
    });

    test('damaged data is refused by the robot and the update is aborted', () async {
      final img = makeImage(30000, seed: 8);
      final bot = FakeRobot();
      // the CRC is made from the real image, but one byte arrives changed
      final other = Uint8List.fromList(img)..[20000] ^= 0xFF;
      final evil = _SwapPort(bot, other);
      await expectLater(OtaTransfer(evil, img).run(), throwsA(isA<OtaException>()));
      expect(bot.done, isFalse);
      expect(bot.commands.any((c) => c['c'] == 'ota_abort'), isTrue);
    });

    test('cancel stops the update and tells the robot', () async {
      final img = makeImage(400000, seed: 9);
      final bot = FakeRobot();
      late OtaTransfer t;
      t = OtaTransfer(bot, img, onProgress: (s, _) {
        if (s > 100000) t.cancel();
      });
      await expectLater(t.run(), throwsA(isA<OtaException>()));
      expect(bot.commands.any((c) => c['c'] == 'ota_abort'), isTrue);
      expect(bot.done, isFalse);
    });
  });
}

/// Sends packets taken from a different (damaged) image than the CRC was made from.
class _SwapPort implements OtaPort {
  _SwapPort(this.inner, this.other);
  final FakeRobot inner;
  final Uint8List other;
  @override
  int get payload => inner.payload;
  @override
  bool get canWriteNoResponse => true;
  @override
  Stream<Map<String, dynamic>> get events => inner.events;
  @override
  Future<void> command(Map<String, dynamic> msg) => inner.command(msg);
  @override
  Future<void> writePacket(Uint8List p, {required bool noResponse}) {
    final off = p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24);
    final q = Uint8List.fromList(p)..setRange(4, p.length, other, off);
    return inner.writePacket(q, noResponse: noResponse);
  }
}
