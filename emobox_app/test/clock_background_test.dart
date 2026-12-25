// Clock picture conversion: crop to square, 240 x 240, darken, RGB565 little endian.
import 'dart:typed_data';
import 'dart:ui' as ui;

import 'package:emobox_app/clock_background.dart';
import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';

Future<Uint8List> pngOf(int w, int h, Color left, Color right) async {
  final rec = ui.PictureRecorder();
  final c = Canvas(rec);
  c.drawRect(Rect.fromLTWH(0, 0, w / 2, h.toDouble()), Paint()..color = left);
  c.drawRect(Rect.fromLTWH(w / 2, 0, w / 2, h.toDouble()), Paint()..color = right);
  final img = await rec.endRecording().toImage(w, h);
  return (await img.toByteData(format: ui.ImageByteFormat.png))!.buffer.asUint8List();
}

int px(Uint8List b, int x, int y) => b[(y * 240 + x) * 2] | (b[(y * 240 + x) * 2 + 1] << 8);

void main() {
  testWidgets('wide photo -> centre square, 240x240, RGB565', (tester) async {
    await tester.runAsync(() async {
      // 480 x 240 photo: left half red, right half blue; the centre square is half red, half blue
      final photo = await pngOf(480, 240, const Color(0xFFFF0000), const Color(0xFF0000FF));
      final r = await ClockBackground.prepare(photo, 0);
      expect(r.rgb565.length, 240 * 240 * 2);
      expect(r.png.isNotEmpty, isTrue);
      expect(px(r.rgb565, 20, 120), 0xF800, reason: 'left side of the crop is pure red');
      expect(px(r.rgb565, 220, 120), 0x001F, reason: 'right side of the crop is pure blue');
    });
  });

  testWidgets('darken 50 % halves the brightness', (tester) async {
    await tester.runAsync(() async {
      final photo = await pngOf(300, 300, Colors.white, Colors.white);
      final r = await ClockBackground.prepare(photo, 0.5);
      final v = px(r.rgb565, 120, 120);
      final red5 = v >> 11;
      expect(red5, inInclusiveRange(14, 17), reason: 'white darkened 50 % is mid grey');
    });
  });
}
