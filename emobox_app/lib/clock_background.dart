// EMOBOX app - the user's own picture behind the robot's clock.
//
// The photo is cropped to the middle square, scaled to the robot's 240 x 240
// screen, darkened so the clock stays readable, converted to RGB565 (the
// display's colour format, 115 200 bytes) and sent over Bluetooth with the same
// checked, resend-on-loss transfer used for firmware updates ('bg' commands).
// The robot stores it in flash and draws the clock on top of it.
import 'dart:convert';
import 'dart:math' as math;
import 'dart:typed_data';
import 'dart:ui' as ui;

import 'package:flutter/material.dart';
import 'package:image_picker/image_picker.dart';
import 'package:shared_preferences/shared_preferences.dart';

import 'bot_link.dart';
import 'ota_transfer.dart';

class ClockBackground extends ChangeNotifier {
  ClockBackground._() {
    _load();
  }
  static final ClockBackground instance = ClockBackground._();
  static const size = 240;

  /// What the robot shows (already darkened), for the app's preview.
  Uint8List? previewPng;

  /// How much the picture is darkened, 0 .. 0.8.
  double dim = 0.4;
  bool busy = false;
  double progress = 0;
  String message = '';
  OtaTransfer? _transfer;

  BotLink get _link => BotLink.instance;

  /// The connected robot can take a picture (firmware 2.4+ with a storage partition).
  bool get robotSupports => _link.connected && _link.hasOtaChannel && _link.clk['bgok'] == true;
  bool get robotHasPicture => _link.clk['bg'] == true;

  Future<void> _load() async {
    try {
      final p = await SharedPreferences.getInstance();
      final s = p.getString('clock_bg_png');
      if (s != null) previewPng = base64Decode(s);
      dim = p.getDouble('clock_bg_dim') ?? dim;
      notifyListeners();
    } catch (_) {}
  }

  void setDim(double v) {
    dim = v.clamp(0, 0.8);
    notifyListeners();
    SharedPreferences.getInstance().then((p) => p.setDouble('clock_bg_dim', dim));
  }

  void cancel() => _transfer?.cancel();

  /// Lets the user choose a photo, then sends it. Never throws.
  Future<void> chooseAndSend() async {
    if (busy) return;
    try {
      final x = await ImagePicker().pickImage(source: ImageSource.gallery, maxWidth: 1080, maxHeight: 1080);
      if (x == null) return;
      final bytes = await x.readAsBytes();
      await sendImage(bytes);
    } catch (e) {
      _done('Could not open that picture.');
    }
  }

  Future<void> sendImage(Uint8List photo) async {
    if (busy) return;
    if (!robotSupports) {
      _done('Update the robot to 2.4 (Settings > Robot software) to use your own clock picture.');
      return;
    }
    busy = true;
    progress = 0;
    message = 'Preparing the picture…';
    notifyListeners();
    try {
      final r = await prepare(photo, dim);
      message = 'Sending to the robot…';
      notifyListeners();
      _transfer = OtaTransfer(BotOtaPort(_link), r.rgb565, kind: 'bg', onProgress: (s, t) {
        progress = t == 0 ? 0 : s / t;
        notifyListeners();
      });
      await _transfer!.run();
      previewPng = r.png;
      final p = await SharedPreferences.getInstance();
      await p.setString('clock_bg_png', base64Encode(r.png));
      _done('Picture set. The robot shows it behind the clock.');
    } on OtaException catch (e) {
      _done(e.message);
    } catch (e) {
      _done('Sending stopped. The robot keeps its previous clock.');
    } finally {
      _transfer = null;
    }
  }

  Future<void> remove() async {
    await _link.send({'c': 'bg_clear'});
    previewPng = null;
    final p = await SharedPreferences.getInstance();
    await p.remove('clock_bg_png');
    _done('Picture removed.');
  }

  void _done(String m) {
    busy = false;
    message = m;
    notifyListeners();
  }

  /// Square-crops, scales to 240 x 240, darkens; returns RGB565 (little endian)
  /// for the robot and a PNG for the app's preview.
  static Future<({Uint8List rgb565, Uint8List png})> prepare(Uint8List photo, double dim) async {
    final codec = await ui.instantiateImageCodec(photo);
    final img = (await codec.getNextFrame()).image;
    final side = math.min(img.width, img.height).toDouble();
    final src = Rect.fromLTWH((img.width - side) / 2, (img.height - side) / 2, side, side);
    const dst = Rect.fromLTWH(0, 0, 240, 240);
    final rec = ui.PictureRecorder();
    final c = Canvas(rec, dst);
    c.drawImageRect(img, src, dst, Paint()..filterQuality = FilterQuality.high);
    if (dim > 0) c.drawRect(dst, Paint()..color = Colors.black.withValues(alpha: dim));
    final out = await rec.endRecording().toImage(size, size);
    final rgba = (await out.toByteData(format: ui.ImageByteFormat.rawRgba))!.buffer.asUint8List();
    final png = (await out.toByteData(format: ui.ImageByteFormat.png))!.buffer.asUint8List();
    img.dispose();
    out.dispose();
    final b = Uint8List(size * size * 2);
    for (var i = 0, j = 0; i < rgba.length; i += 4, j += 2) {
      final v = ((rgba[i] >> 3) << 11) | ((rgba[i + 1] >> 2) << 5) | (rgba[i + 2] >> 3);
      b[j] = v & 0xFF;
      b[j + 1] = v >> 8;
    }
    return (rgb565: b, png: png);
  }
}
