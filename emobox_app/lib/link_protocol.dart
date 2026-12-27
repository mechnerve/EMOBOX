// EMOBOX app - the parts of the Bluetooth link that don't need a radio, so they can be
// tested on a computer (test/link_protocol_test.dart).
//
// FrameAssembler: the robot (firmware 2.6.3+) sends a message longer than one Bluetooth
//   packet in pieces: 0x02 + part ... 0x03 + last part. A packet that starts with '{' is a
//   whole message. Older robots cut long messages off instead; those just fail to parse.
//
// LinkHealth: decides when to warn "the robot is not answering" and when the link is dead
//   and should be reopened. One lost receipt is normal radio life and must not scare the user.
import 'dart:convert';

class FrameAssembler {
  static const int _more = 0x02, _last = 0x03, _maxBytes = 4096;
  final List<int> _buf = [];
  bool _inside = false;

  /// Feed one notification; returns a whole message when one is complete.
  String? add(List<int> packet) {
    if (packet.isEmpty) return null;
    final head = packet.first;
    if (head == _more || head == _last) {
      if (head == _more && !_inside) _buf.clear();   // first piece of a new message
      _inside = head == _more;
      _buf.addAll(packet.skip(1));
      if (_buf.length > _maxBytes) {                 // never grow without end on garbage
        _buf.clear();
        _inside = false;
        return null;
      }
      if (head == _more) return null;
      final s = utf8.decode(_buf, allowMalformed: true);
      _buf.clear();
      return s;
    }
    _buf.clear();                                    // a whole message: drop any half-received one
    _inside = false;
    return utf8.decode(packet, allowMalformed: true);
  }

  void reset() {
    _buf.clear();
    _inside = false;
  }
}

/// Splits a message the way the robot does (used by tests and the robot simulator).
List<List<int>> splitForPacket(String json, int mtu) {
  final bytes = utf8.encode(json);
  final room = mtu > 23 ? mtu - 3 : 20;
  if (bytes.length <= room) return [bytes];
  final out = <List<int>>[];
  final step = room - 1;
  for (var off = 0; off < bytes.length; off += step) {
    final end = (off + step < bytes.length) ? off + step : bytes.length;
    out.add([end >= bytes.length ? 0x03 : 0x02, ...bytes.sublist(off, end)]);
  }
  return out;
}

enum LinkAction { ok, warn, reopen }

class _Cmd {
  _Cmd(this.id, this.at, this.state);
  final int id;
  final DateTime at;
  int state; // 0 waiting, 1 confirmed, 2 missed
}

class LinkHealth {
  LinkHealth({
    this.ackTimeout = const Duration(seconds: 3),
    this.warnAfter = 2,
    this.reopenAfter = 4,
    this.silence = const Duration(seconds: 16),
  });

  /// A command counts as missed if its receipt hasn't come back in this time.
  final Duration ackTimeout;

  /// Latest commands missed in a row before the warning shows (one alone is normal).
  final int warnAfter;

  /// Latest commands missed in a row before the link is reopened.
  final int reopenAfter;

  /// The robot sends its state every 5 s. Nothing at all for this long = dead link.
  final Duration silence;

  final List<_Cmd> _recent = []; // last commands in the order they were sent
  DateTime? _lastRx;
  bool _armed = false; // a whole state message came on this link (big packets work)

  /// Commands at the end of the list that were missed, newest first, until one confirmed.
  /// Commands still waiting (younger than [ackTimeout]) don't count either way.
  int get missedInARow {
    var n = 0;
    for (var i = _recent.length - 1; i >= 0; i--) {
      final c = _recent[i];
      if (c.state == 0) continue;
      if (c.state == 1) break;
      n++;
    }
    return n;
  }

  bool get problem => missedInARow >= warnAfter;
  int get pending => _recent.where((c) => c.state == 0).length;

  /// New link: forget everything.
  void reset() {
    _recent.clear();
    _lastRx = null;
    _armed = false;
  }

  void _add(_Cmd c) {
    _recent.add(c);
    if (_recent.length > 40) _recent.removeAt(0);
  }

  void sent(int id, DateTime now) => _add(_Cmd(id, now, 0));

  /// A write the phone could not even hand to the radio.
  void writeFailed([DateTime? now]) => _add(_Cmd(-1, now ?? DateTime.now(), 2));

  /// A receipt (even a late one) for the newest command with that number.
  void acked(int id, DateTime now) {
    _lastRx = now;
    for (var i = _recent.length - 1; i >= 0; i--) {
      if (_recent[i].id == id) {
        _recent[i].state = 1;
        return;
      }
    }
  }

  /// A whole, valid message arrived. [isState]: the robot's 5-second status message.
  void received(DateTime now, {bool isState = false}) {
    _lastRx = now;
    if (isState) _armed = true;
  }

  LinkAction check(DateTime now) {
    for (final c in _recent) {
      if (c.state == 0 && now.difference(c.at) > ackTimeout) c.state = 2;
    }
    final missed = missedInARow;
    if (missed >= reopenAfter) return LinkAction.reopen;
    // only once state messages are known to get through: older robots on a small-packet
    // link never deliver one, and that must not look like a dead link
    if (_armed && _lastRx != null && now.difference(_lastRx!) > silence) return LinkAction.reopen;
    return missed >= warnAfter ? LinkAction.warn : LinkAction.ok;
  }
}

/// Command numbers go 1..99 and round again: a receipt {"t":"ack","id":99} is 19 bytes, so it
/// fits even in the smallest Bluetooth packet (20 bytes) on robots older than 2.6.3.
class AckIds {
  int _n = 0;
  int next() {
    _n = _n % 99 + 1;
    return _n;
  }

  void reset() => _n = 0;
}
