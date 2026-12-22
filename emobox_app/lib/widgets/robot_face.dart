// Live preview of the robot's round screen. Mirrors the firmware's face:
// same moods, eye colour, size and brightness, with blinking and glances.
import 'dart:math' as math;

import 'package:flutter/material.dart';
import 'package:flutter/scheduler.dart';

class RobotFace extends StatefulWidget {
  final String mood;
  final Color color;
  final double size; // 60..130 (%)
  final double brightness; // 10..100 (%)
  final double diameter;
  final bool sleeping;
  const RobotFace({
    super.key,
    required this.mood,
    required this.color,
    this.size = 100,
    this.brightness = 85,
    this.diameter = 200,
    this.sleeping = false,
  });

  @override
  State<RobotFace> createState() => _RobotFaceState();
}

class _RobotFaceState extends State<RobotFace> with SingleTickerProviderStateMixin {
  late final Ticker _ticker;
  final _rnd = math.Random();
  double _t = 0; // seconds
  double _nextBlink = 2.5, _blinkStart = -10, _nextLook = 1.5;
  double _gx = 0, _gy = 0, _tx = 0, _ty = 0, _vx = 0, _vy = 0;

  @override
  void initState() {
    super.initState();
    _ticker = createTicker((d) {
      final t = d.inMicroseconds / 1e6;
      if (t >= _nextBlink) {
        _blinkStart = t;
        _nextBlink = t + (_rnd.nextInt(5) == 0 ? 0.26 : 2.2 + _rnd.nextDouble() * 3.8);
      }
      if (t >= _nextLook) {
        _tx = _rnd.nextInt(3) == 0 ? 0 : _rnd.nextDouble() * 2 - 1;
        _ty = _rnd.nextInt(3) == 0 ? 0 : (_rnd.nextDouble() * 1.2 - 0.6);
        _nextLook = t + 1.2 + _rnd.nextDouble() * 2.8;
      }
      _vx = _vx * 0.55 + (_tx - _gx) * 0.28;
      _vy = _vy * 0.55 + (_ty - _gy) * 0.28;
      _gx += _vx;
      _gy += _vy;
      setState(() => _t = t);
    })
      ..start();
  }

  @override
  void didUpdateWidget(RobotFace old) {
    super.didUpdateWidget(old);
    if (old.mood != widget.mood) _blinkStart = _t; // mood changes behind a blink, like the robot
  }

  @override
  void dispose() {
    _ticker.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final d = widget.diameter;
    return RepaintBoundary(
      child: Container(
        width: d,
        height: d,
        decoration: BoxDecoration(
          shape: BoxShape.circle,
          color: Colors.black,
          border: Border.all(color: const Color(0xFF1E2A36), width: 6),
          boxShadow: [
            BoxShadow(color: widget.color.withValues(alpha: 0.22 * widget.brightness / 100), blurRadius: 40, spreadRadius: 2),
          ],
        ),
        child: CustomPaint(
          painter: _FacePainter(
            t: _t,
            blinkT: _t - _blinkStart,
            gx: _gx,
            gy: _gy,
            mood: widget.mood,
            color: widget.color,
            size: widget.size / 100,
            bright: widget.brightness / 100,
            sleeping: widget.sleeping,
          ),
        ),
      ),
    );
  }
}

class _FacePainter extends CustomPainter {
  final double t, blinkT, gx, gy, size, bright;
  final String mood;
  final Color color;
  final bool sleeping;
  _FacePainter({
    required this.t,
    required this.blinkT,
    required this.gx,
    required this.gy,
    required this.mood,
    required this.color,
    required this.size,
    required this.bright,
    required this.sleeping,
  });

  @override
  void paint(Canvas canvas, Size sz) {
    final k = sz.width / 240.0; // the robot's screen is 240 px wide
    canvas.save();
    canvas.clipPath(Path()..addOval(Offset.zero & sz));
    canvas.scale(k);
    final eyeColor = Color.lerp(Colors.black, color, bright.clamp(0.1, 1.0))!;
    final paint = Paint()..color = eyeColor;
    final black = Paint()..color = Colors.black;

    if (sleeping) {
      final w = 58 * size, gap = 22 * size;
      for (final side in [-1, 1]) {
        final cx = 120 + side * (w / 2 + gap / 2);
        canvas.drawRRect(
            RRect.fromRectAndRadius(Rect.fromLTWH(cx - w / 2, 126, w, 6), const Radius.circular(3)),
            Paint()..color = eyeColor.withValues(alpha: 0.5));
      }
      final z = (t * 25) % 100;
      final tp = TextPainter(
        text: TextSpan(text: 'z', style: TextStyle(color: eyeColor.withValues(alpha: 0.7), fontSize: 16 + z / 6, fontWeight: FontWeight.bold)),
        textDirection: TextDirection.ltr,
      )..layout();
      tp.paint(canvas, Offset(150 + z / 4, 80 - z / 2));
      canvas.restore();
      return;
    }

    // blink: 1 open .. 0 closed, eased (same timing as the firmware)
    double blink = 1;
    final bt = blinkT * 1000;
    if (bt >= 0 && bt < 85) {
      blink = 0.5 + 0.5 * math.cos(math.pi * bt / 85);
    } else if (bt >= 85 && bt < 205) {
      blink = 0.5 - 0.5 * math.cos(math.pi * (bt - 85) / 120);
    }
    blink = math.max(blink, 0.06);
    if (mood == 'sleepy') blink = math.min(blink, 0.45);

    final breath = 1 + math.sin(t * 1000 / 640) * 0.06;
    final jx = math.sin(t * 1000 / 730) * 0.09, jy = math.sin(t * 1000 / 1130) * 0.08;
    var w = 58 * size, h = 72 * size * breath, r = 20 * size;
    final gap = 22 * size;
    final ox = (gx + jx) * 22, oy = (gy + jy) * 16;
    final bounce = mood == 'excited' ? math.sin(t * 1000 / 90) * 6 : 0.0;
    if (mood == 'surprised') {
      w *= 1.15;
      h *= 1.15;
      r = w / 2;
    }

    for (final side in [-1, 1]) {
      final cx = 120 + side * (w / 2 + gap / 2) + ox;
      final cy = 120 + oy + bounce;
      if (mood == 'love') {
        _heart(canvas, cx, cy, 30 * size + math.sin(t * 1000 / 160) * 3, Paint()..color = Color.lerp(Colors.black, const Color(0xFFFF2870), bright)!);
        continue;
      }
      final eh = math.max(4.0, h * blink);
      final x0 = cx - w / 2, y0 = cy - eh / 2;
      canvas.drawRRect(RRect.fromRectAndRadius(Rect.fromLTWH(x0, y0, w, eh), Radius.circular(math.min(r, eh / 2))), paint);
      switch (mood) {
        case 'happy':
        case 'excited':
          canvas.drawOval(
              Rect.fromCenter(center: Offset(cx, y0 + eh + h * 0.18), width: w * 1.5, height: h), black);
          break;
        case 'sad':
          canvas.drawPath(
              Path()
                ..moveTo(x0 - 2, y0 - 2)
                ..lineTo(x0 + w + 2, y0 - 2)
                ..lineTo(side < 0 ? x0 - 2 : x0 + w + 2, y0 + eh * 0.5)
                ..close(),
              black);
          break;
        case 'angry':
          canvas.drawPath(
              Path()
                ..moveTo(x0 - 2, y0 - 2)
                ..lineTo(x0 + w + 2, y0 - 2)
                ..lineTo(side < 0 ? x0 + w + 2 : x0 - 2, y0 + eh * 0.5)
                ..close(),
              black);
          break;
      }
    }
    canvas.restore();
  }

  void _heart(Canvas c, double cx, double cy, double r, Paint p) {
    c.drawCircle(Offset(cx - r / 2, cy - r / 4), r / 2 + 2, p);
    c.drawCircle(Offset(cx + r / 2, cy - r / 4), r / 2 + 2, p);
    c.drawPath(
        Path()
          ..moveTo(cx - r - 1, cy)
          ..lineTo(cx + r + 1, cy)
          ..lineTo(cx, cy + r + 4)
          ..close(),
        p);
  }

  @override
  bool shouldRepaint(_FacePainter o) => true;
}
