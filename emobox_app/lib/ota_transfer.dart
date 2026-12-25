// EMOBOX app - sends a firmware file to the robot over Bluetooth.
//
// Protocol (see EMOBOX_Firmware/ota.h):
//   app  -> {"c":"ota_begin","size":N,"crc":CRC32}     robot -> {"t":"ota","s":"ready"}
//   app  -> packets on the OTA characteristic: 4-byte offset (LE) + data,
//           at most 4 KB ahead of the last answer
//   robot-> {"t":"ota","ok":N}   N = bytes safely in flash (resend from N if it is short)
//   app  -> {"c":"ota_end"}                            robot -> {"t":"ota","s":"done"} and restarts
// Any {"t":"ota","s":"error","msg":..} stops the update; the robot keeps its old firmware.
//
// Pure Dart (no Flutter / Bluetooth imports) so it is unit tested with a simulated robot.
import 'dart:async';
import 'dart:typed_data';

/// What the transfer needs from the Bluetooth link.
abstract class OtaPort {
  /// Data bytes per packet (Bluetooth packet size minus the 4-byte offset).
  int get payload;

  /// The robot accepts fast "write without response" packets.
  bool get canWriteNoResponse;
  Future<void> writePacket(Uint8List packet, {required bool noResponse});
  Future<void> command(Map<String, dynamic> msg);

  /// Messages {"t":"ota",...} from the robot.
  Stream<Map<String, dynamic>> get events;
}

class OtaException implements Exception {
  final String message;
  OtaException(this.message);
  @override
  String toString() => message;
}

// ------------------------------------------------------------------ CRC-32
final Uint32List _crcTable = () {
  final t = Uint32List(256);
  for (var n = 0; n < 256; n++) {
    var c = n;
    for (var k = 0; k < 8; k++) {
      c = (c & 1) != 0 ? 0xEDB88320 ^ (c >> 1) : c >> 1;
    }
    t[n] = c;
  }
  return t;
}();

/// CRC-32 (IEEE / zlib), the same as crc32Update() in the firmware.
int crc32(List<int> data) {
  var c = 0xFFFFFFFF;
  for (final b in data) {
    c = _crcTable[(c ^ b) & 0xFF] ^ (c >> 8);
  }
  return (c ^ 0xFFFFFFFF) & 0xFFFFFFFF;
}

// --------------------------------------------------------- image checks
class FirmwareInfo {
  final String version;
  final int size;
  const FirmwareInfo(this.version, this.size);
}

/// Checks a downloaded file really is EMOBOX firmware for an ESP32-C3 before
/// anything is sent. Throws [OtaException] with a plain-language reason.
FirmwareInfo checkFirmware(Uint8List b, {int maxSize = 0, String? expectVersion}) {
  if (b.length < 4096) throw OtaException('The download is too small to be robot firmware.');
  if (b[0] != 0xE9) throw OtaException('The download is not ESP32 firmware.');
  final chip = b[12] | (b[13] << 8);
  if (chip != 0x0005) throw OtaException('This firmware is for a different chip (not the ESP32-C3).');
  const marker = 'EMOBOX-FW:';
  final m = marker.codeUnits;
  var at = -1;
  for (var i = 0; i + m.length < b.length && at < 0; i++) {
    var hit = true;
    for (var k = 0; k < m.length; k++) {
      if (b[i + k] != m[k]) {
        hit = false;
        break;
      }
    }
    if (hit) at = i + m.length;
  }
  if (at < 0) throw OtaException('This file is not EMOBOX robot firmware.');
  final v = StringBuffer();
  for (var i = at; i < b.length && i < at + 16; i++) {
    final c = b[i];
    if ((c >= 0x30 && c <= 0x39) || c == 0x2E) {
      v.writeCharCode(c);
    } else {
      break;
    }
  }
  final version = v.toString();
  if (!RegExp(r'^\d+\.\d+\.\d+$').hasMatch(version)) throw OtaException('Could not read the firmware version.');
  if (expectVersion != null && version != expectVersion) {
    throw OtaException('Downloaded firmware says $version, expected $expectVersion.');
  }
  if (maxSize > 0 && b.length > maxSize) {
    throw OtaException('The new firmware (${b.length ~/ 1024} KB) does not fit this robot\'s update space '
        '(${maxSize ~/ 1024} KB). Flash it once by USB.');
  }
  return FirmwareInfo(version, b.length);
}

/// -1 / 0 / 1 for "1.2.3"-style versions (missing parts count as 0).
int compareVersions(String a, String b) {
  List<int> p(String s) => s.split('.').map((e) => int.tryParse(e.trim()) ?? 0).toList();
  final x = p(a), y = p(b);
  for (var i = 0; i < 3; i++) {
    final d = (i < x.length ? x[i] : 0) - (i < y.length ? y[i] : 0);
    if (d != 0) return d < 0 ? -1 : 1;
  }
  return 0;
}

// --------------------------------------------------------------- transfer
class OtaTransfer {
  final OtaPort port;
  final Uint8List image;
  final void Function(int sent, int total)? onProgress;
  final int window;
  final Duration ackTimeout;
  final Duration beginTimeout;
  final Duration endTimeout;
  final int maxStalls;

  /// 'ota' for firmware, 'bg' for the clock background picture (same protocol).
  final String kind;

  OtaTransfer(
    this.port,
    this.image, {
    this.onProgress,
    this.window = 4096,
    this.ackTimeout = const Duration(seconds: 3),
    this.beginTimeout = const Duration(seconds: 20),
    this.endTimeout = const Duration(seconds: 20),
    this.maxStalls = 8,
    this.kind = 'ota',
  });

  final List<Map<String, dynamic>> _inbox = [];
  Completer<void>? _arrived;
  bool _cancelled = false;
  bool _noResponse = true;
  int _writeFailures = 0;

  /// Number of packets that had to be sent again (for the log / tests).
  int resent = 0;

  void cancel() {
    _cancelled = true;
    final c = _arrived;
    if (c != null && !c.isCompleted) c.complete();
  }

  Future<void> run() async {
    final sub = port.events.listen((m) {
      _inbox.add(m);
      final c = _arrived;
      if (c != null && !c.isCompleted) c.complete();
    });
    var started = false;
    try {
      _noResponse = port.canWriteNoResponse;
      final total = image.length;
      await port.command({'c': '${kind}_begin', 'size': total, 'crc': crc32(image)});
      final r = await _wait((m) => m['s'] == 'ready' || m['s'] == 'error', beginTimeout);
      if (r == null) throw OtaException('The robot did not answer. Is it switched on and close by?');
      _throwIfError(r);
      started = true;

      var ok = 0;
      var stalls = 0;
      onProgress?.call(0, total);
      while (ok < total) {
        if (_cancelled) throw OtaException('Cancelled.');
        final end = (ok + window < total) ? ok + window : total;
        final step = port.payload.clamp(16, 1024);
        for (var off = ok; off < end; off += step) {
          if (_cancelled) throw OtaException('Cancelled.');
          final n = (off + step <= end) ? step : end - off;
          final pkt = Uint8List(4 + n);
          pkt[0] = off & 0xFF;
          pkt[1] = (off >> 8) & 0xFF;
          pkt[2] = (off >> 16) & 0xFF;
          pkt[3] = (off >> 24) & 0xFF;
          pkt.setRange(4, 4 + n, image, off);
          await _write(pkt);
        }
        // the robot answers with how much is safely in flash. Answers about older
        // windows can still be on their way: only accept progress past [ok], or a
        // "gap" answer caused by a packet of THIS window.
        final start = ok;
        var a = await _wait((m) {
          if (m['s'] == 'error') return true;
          final got = m['ok'];
          if (got is! num) return false;
          if (got > start) return true;
          final g = m['gap'];
          return g is num && g >= start && g < end;
        }, ackTimeout);
        if (a == null) {
          // no answer: ask where it is
          if (++stalls > maxStalls) throw OtaException('The robot stopped answering during the update.');
          await port.command({'c': 'ota_status'});
          a = await _wait((m) => m.containsKey('ok') || m['s'] == 'error', ackTimeout);
          if (a == null) continue;
        }
        _throwIfError(a);
        final got = (a['ok'] as num?)?.toInt() ?? ok;
        if (got > total) throw OtaException('The robot reported more data than was sent.');
        if (got < end) resent++;
        if (got > ok) {
          stalls = 0;
        } else if (++stalls > maxStalls * 4) {
          throw OtaException('The update is not making progress. Move the phone closer and try again.');
        }
        ok = got;
        onProgress?.call(ok, total);
      }

      await port.command({'c': '${kind}_end'});
      final e = await _wait((m) => m['s'] == 'done' || m['s'] == 'error', endTimeout);
      if (e == null) throw OtaException('The robot did not confirm the update.');
      _throwIfError(e);
    } catch (e) {
      if (started) {
        try {
          await port.command({'c': 'ota_abort'});
        } catch (_) {}
      }
      rethrow;
    } finally {
      await sub.cancel();
    }
  }

  void _throwIfError(Map<String, dynamic> m) {
    if (m['s'] == 'error') {
      final msg = (m['msg'] as String?) ?? 'unknown error';
      throw OtaException('The robot refused the update: $msg');
    }
  }

  /// Takes the first message in the inbox that matches; waits up to [t].
  Future<Map<String, dynamic>?> _wait(bool Function(Map<String, dynamic>) test, Duration t) async {
    final deadline = DateTime.now().add(t);
    while (true) {
      while (_inbox.isNotEmpty) {
        final m = _inbox.removeAt(0);
        if (test(m)) return m;
      }
      if (_cancelled) return null;
      final left = deadline.difference(DateTime.now());
      if (left <= Duration.zero) return null;
      _arrived = Completer<void>();
      try {
        await _arrived!.future.timeout(left);
      } on TimeoutException {
        return null;
      }
    }
  }

  /// Fast writes first; if the phone's Bluetooth keeps refusing them, switch to
  /// slower confirmed writes for the rest of the update.
  Future<void> _write(Uint8List pkt) async {
    var attempt = 0;
    while (true) {
      try {
        await port.writePacket(pkt, noResponse: _noResponse);
        _writeFailures = 0;
        return;
      } catch (e) {
        attempt++;
        _writeFailures++;
        if (_noResponse && _writeFailures >= 3) {
          _noResponse = false; // safer mode on this phone
          attempt = 0;
          continue;
        }
        if (attempt >= 4) throw OtaException('Bluetooth write failed: $e');
        await Future<void>.delayed(Duration(milliseconds: 40 * attempt));
      }
    }
  }
}
