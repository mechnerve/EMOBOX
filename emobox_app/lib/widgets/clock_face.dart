import 'dart:async';
import 'dart:math' as math;

import 'package:flutter/material.dart';

/// Live preview of the robot's clock screen. Same four styles as the firmware:
/// 0 digital, 1 classic analog, 2 minimal analog, 3 ring.
class ClockFacePreview extends StatefulWidget {
  final int style;
  final bool h24, seconds, date;
  final Color color;
  final double size;
  const ClockFacePreview({
    super.key,
    required this.style,
    required this.h24,
    required this.seconds,
    required this.date,
    required this.color,
    this.size = 190,
  });

  @override
  State<ClockFacePreview> createState() => _ClockFacePreviewState();
}

class _ClockFacePreviewState extends State<ClockFacePreview> {
  Timer? _t;
  DateTime _now = DateTime.now();

  @override
  void initState() {
    super.initState();
    _t = Timer.periodic(const Duration(seconds: 1), (_) => setState(() => _now = DateTime.now()));
  }

  @override
  void dispose() {
    _t?.cancel();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    return Container(
      width: widget.size,
      height: widget.size,
      decoration: BoxDecoration(
        shape: BoxShape.circle,
        color: Colors.black,
        border: Border.all(color: const Color(0xFF1E2A36), width: 5),
        boxShadow: [BoxShadow(color: widget.color.withValues(alpha: .25), blurRadius: 28)],
      ),
      child: CustomPaint(
        painter: _ClockPainter(widget.style, widget.h24, widget.seconds, widget.date, widget.color, _now),
      ),
    );
  }
}

class _ClockPainter extends CustomPainter {
  final int style;
  final bool h24, sec, date;
  final Color acc;
  final DateTime t;
  _ClockPainter(this.style, this.h24, this.sec, this.date, this.acc, this.t);

  static const _days = ['MON', 'TUE', 'WED', 'THU', 'FRI', 'SAT', 'SUN'];
  static const _mons = ['JAN', 'FEB', 'MAR', 'APR', 'MAY', 'JUN', 'JUL', 'AUG', 'SEP', 'OCT', 'NOV', 'DEC'];

  @override
  void paint(Canvas c, Size size) {
    final k = size.width / 240; // work in the robot's 240 px screen units
    c.scale(k);
    const ctr = Offset(120, 120);
    final white = Colors.white;
    final muted = Colors.white.withValues(alpha: .55);
    final dim = acc.withValues(alpha: .28);
    final dateLine = '${_days[t.weekday - 1]} ${t.day} ${_mons[t.month - 1]}';
    Offset at(double a, double r) => ctr + Offset(math.cos(a) * r, math.sin(a) * r);
    double ang(double frac) => frac * 2 * math.pi - math.pi / 2;

    if (style == 1 || style == 2) {
      final classic = style == 1;
      for (var i = 0; i < 60; i++) {
        final a = ang(i / 60);
        if (i % 5 == 0) {
          final q = i % 15 == 0;
          if (classic) {
            c.drawLine(at(a, q ? 94 : 99), at(a, 113), Paint()..color = acc..strokeWidth = q ? 5 : 3);
          } else {
            c.drawCircle(at(a, 106), q ? 5 : 3, Paint()..color = acc);
          }
        } else if (classic) {
          c.drawCircle(at(a, 108), 1.2, Paint()..color = dim);
        }
      }
      if (classic) {
        _text(c, '12', const Offset(120, 42), 26, white);
        _text(c, '6', const Offset(120, 202), 26, white);
        _text(c, '3', const Offset(197, 121), 26, white);
        _text(c, '9', const Offset(43, 121), 26, white);
      }
      if (date) {
        final r = RRect.fromRectAndRadius(Rect.fromCenter(center: const Offset(120, 160), width: 128, height: 24), const Radius.circular(6));
        c.drawRRect(r, Paint()..color = Colors.white.withValues(alpha: .08));
        _text(c, dateLine, const Offset(120, 160), 15, muted);
      }
      final hc = classic ? white : acc;
      _hand(c, ang(((t.hour % 12) + t.minute / 60) / 12), 56, 10, 9, hc);
      _hand(c, ang((t.minute + t.second / 60) / 60), 88, 12, 7, hc);
      if (sec) {
        final a = ang(t.second / 60);
        if (classic) {
          _hand(c, a, 100, 22, 2.5, acc);
        } else {
          c.drawCircle(at(a, 92), 4, Paint()..color = white);
        }
      }
      c.drawCircle(ctr, 7, Paint()..color = acc);
      c.drawCircle(ctr, 3, Paint()..color = Colors.black);
      return;
    }

    var h = t.hour;
    var ap = '';
    if (!h24) {
      ap = h < 12 ? 'AM' : 'PM';
      h = h % 12;
      if (h == 0) h = 12;
    }
    final mm = t.minute.toString().padLeft(2, '0');
    final time = h24 ? '${h.toString().padLeft(2, '0')}:$mm' : '$h:$mm';
    if (style == 3) {
      final lit = sec ? t.second : t.minute;
      for (var i = 0; i < 60; i++) {
        final a = ang(i / 60);
        final big = i % 5 == 0;
        c.drawLine(at(a, big ? 100 : 104), at(a, 114),
            Paint()..color = i <= lit ? acc : dim..strokeWidth = big ? 2.6 : 1.6);
      }
      _text(c, time, const Offset(120, 112), 52, white, bold: true);
    } else {
      _text(c, time, const Offset(120, 114), 60, acc, bold: true);
      if (sec) c.drawCircle(at(ang(t.second / 60), 108), 5, Paint()..color = acc.withValues(alpha: .7));
    }
    if (ap.isNotEmpty) _text(c, ap, const Offset(120, 74), 16, muted);
    if (date) _text(c, dateLine, const Offset(120, 166), 16, muted);
  }

  void _hand(Canvas c, double a, double len, double tail, double w, Color col) {
    final d = Offset(math.cos(a), math.sin(a));
    final p = Offset(-d.dy, d.dx);
    const o = Offset(120, 120);
    final wt = math.max(1.0, w * .4);
    final path = Path()
      ..moveTo((o - d * tail + p * w / 2).dx, (o - d * tail + p * w / 2).dy)
      ..lineTo((o + d * len + p * wt / 2).dx, (o + d * len + p * wt / 2).dy)
      ..lineTo((o + d * len - p * wt / 2).dx, (o + d * len - p * wt / 2).dy)
      ..lineTo((o - d * tail - p * w / 2).dx, (o - d * tail - p * w / 2).dy)
      ..close();
    c.drawPath(path, Paint()..color = col);
    c.drawCircle(o + d * len, wt / 2, Paint()..color = col);
  }

  void _text(Canvas c, String s, Offset center, double size, Color col, {bool bold = false}) {
    final tp = TextPainter(
      text: TextSpan(
          text: s,
          style: TextStyle(
              color: col,
              fontSize: size,
              fontWeight: bold ? FontWeight.w700 : FontWeight.w600,
              fontFeatures: const [FontFeature.tabularFigures()],
              letterSpacing: bold ? 1 : .5)),
      textDirection: TextDirection.ltr,
    )..layout();
    tp.paint(c, center - Offset(tp.width / 2, tp.height / 2));
  }

  @override
  bool shouldRepaint(_ClockPainter o) =>
      o.t.second != t.second || o.style != style || o.h24 != h24 || o.sec != sec || o.date != date || o.acc != acc;
}
