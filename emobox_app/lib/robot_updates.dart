// EMOBOX app - updates the robot's own software (firmware) from the phone.
//
// New firmware is published by GitHub Actions as a release tagged
// "fw-<version>-build-<N>" with one .bin file. The app compares that version
// with the one the robot reports, and on request:
//   1. downloads the .bin (size + SHA-256 checked against GitHub's record)
//   2. checks it is EMOBOX firmware for the ESP32-C3 and fits the robot
//   3. sends it over Bluetooth (ota_transfer.dart), robot checks CRC + image
//   4. waits for the robot to restart and report the new version.
// The robot keeps its old firmware until the new one has proven it runs.
import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';

import 'package:crypto/crypto.dart';
import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';

import 'bot_link.dart';
import 'ota_transfer.dart';

enum RobotUpdatePhase { idle, downloading, checking, sending, restarting, done, failed }

class RobotUpdates extends ChangeNotifier {
  RobotUpdates._();
  static final RobotUpdates instance = RobotUpdates._();
  static const _repo = 'mechnerve/EMOBOX';
  static const _ctl = MethodChannel('emobox/notif_control');

  // latest published firmware
  String? latestVersion;
  int latestBuild = 0;
  String? _url;
  int _size = 0;
  String? _sha256;
  DateTime? _checkedAt;
  bool checking = false;
  String? checkError;

  // running update
  RobotUpdatePhase phase = RobotUpdatePhase.idle;
  double progress = 0; // 0..1 of the current step
  String message = '';
  OtaTransfer? _transfer;
  bool get busy =>
      phase == RobotUpdatePhase.downloading ||
      phase == RobotUpdatePhase.checking ||
      phase == RobotUpdatePhase.sending ||
      phase == RobotUpdatePhase.restarting;

  BotLink get _link => BotLink.instance;

  /// A newer firmware than the connected robot's is available.
  bool get available {
    final v = latestVersion, fw = _link.firmware;
    return v != null && fw.isNotEmpty && compareVersions(v, fw) > 0;
  }

  /// Ask GitHub for the newest firmware (at most every 20 minutes unless [force]).
  Future<void> check({bool force = false}) async {
    if (checking) return;
    if (!force && _checkedAt != null && DateTime.now().difference(_checkedAt!) < const Duration(minutes: 20)) return;
    checking = true;
    checkError = null;
    notifyListeners();
    try {
      final body = await _getText('https://api.github.com/repos/$_repo/releases?per_page=40');
      final list = jsonDecode(body) as List<dynamic>;
      String? bestV;
      var bestB = 0;
      Map<String, dynamic>? bestAsset;
      final tagRe = RegExp(r'^fw-(\d+\.\d+\.\d+)-build-(\d+)$');
      for (final r in list.cast<Map<String, dynamic>>()) {
        if (r['draft'] == true || r['prerelease'] == true) continue;
        final m = tagRe.firstMatch((r['tag_name'] ?? '').toString());
        if (m == null) continue;
        final v = m.group(1)!, b = int.parse(m.group(2)!);
        Map<String, dynamic>? asset;
        for (final a in (r['assets'] as List<dynamic>? ?? []).cast<Map<String, dynamic>>()) {
          if ((a['name'] ?? '').toString().endsWith('.bin')) asset = a;
        }
        if (asset == null) continue;
        final cmp = bestV == null ? 1 : compareVersions(v, bestV);
        if (cmp > 0 || (cmp == 0 && b > bestB)) {
          bestV = v;
          bestB = b;
          bestAsset = asset;
        }
      }
      latestVersion = bestV;
      latestBuild = bestB;
      _url = bestAsset?['browser_download_url'] as String?;
      _size = (bestAsset?['size'] as num?)?.toInt() ?? 0;
      final digest = bestAsset?['digest'] as String?;
      _sha256 = (digest != null && digest.startsWith('sha256:')) ? digest.substring(7).toLowerCase() : null;
      _checkedAt = DateTime.now();
    } catch (e) {
      checkError = 'Could not check for robot updates (${_short(e)})';
    } finally {
      checking = false;
      notifyListeners();
    }
  }

  void cancel() => _transfer?.cancel();

  void reset() {
    if (busy) return;
    phase = RobotUpdatePhase.idle;
    message = '';
    progress = 0;
    notifyListeners();
  }

  /// Runs the whole update. Never throws; the result is in [phase] / [message].
  Future<void> run() async {
    if (busy) return;
    final version = latestVersion, url = _url;
    if (version == null || url == null) {
      _fail('No robot update found yet. Tap "Check" first.');
      return;
    }
    if (!_link.connected) {
      _fail('Connect to the robot first.');
      return;
    }
    if (!_link.hasOtaChannel) {
      _fail('This robot\'s software (${_link.firmware}) is too old to update from the app. '
          'Upload version 2.2 or newer once with the USB cable; after that, updates come from here.');
      return;
    }
    if (_link.otaSlot <= 0) {
      _fail('The robot was flashed without space for updates. In Arduino IDE choose '
          'Tools > Partition Scheme > "Default 4MB with spiffs" and upload once by USB.');
      return;
    }
    final oldVersion = _link.firmware;
    await _keepScreenOn(true);
    try {
      // 1. download
      _set(RobotUpdatePhase.downloading, 0, 'Downloading $version…');
      final bytes = await _download(url, _size, (p) => _set(RobotUpdatePhase.downloading, p, 'Downloading $version…'));

      // 2. check it
      _set(RobotUpdatePhase.checking, 0, 'Checking the file…');
      if (_size > 0 && bytes.length != _size) throw OtaException('The download is incomplete. Try again.');
      final want = _sha256;
      if (want != null && sha256.convert(bytes).toString() != want) {
        throw OtaException('The download is damaged (fingerprint does not match). Try again.');
      }
      checkFirmware(bytes, maxSize: _link.otaSlot, expectVersion: version);

      // 3. send it
      _set(RobotUpdatePhase.sending, 0, 'Sending to the robot… keep the app open and the phone close');
      final sw = Stopwatch()..start();
      _transfer = OtaTransfer(BotOtaPort(_link), bytes, onProgress: (s, t) {
        final secs = sw.elapsedMilliseconds / 1000;
        final left = s > 0 ? ((t - s) * secs / s).round() : 0;
        _set(RobotUpdatePhase.sending, t == 0 ? 0.0 : s / t,
            s > 0 && secs > 3 ? 'Sending to the robot… about ${left < 5 ? 5 : left} s left' : phaseMessage);
      });
      await _transfer!.run();
      _transfer = null;

      // 4. restart and confirm
      _set(RobotUpdatePhase.restarting, 0, 'Robot is restarting with the new software…');
      final ok = await _waitForVersion(version, oldVersion);
      if (ok) {
        _set(RobotUpdatePhase.done, 1, 'Robot updated to $version');
      } else if (_link.connected && _link.firmware == oldVersion) {
        _fail('The robot went back to $oldVersion because the new software did not start properly. '
            'Nothing is broken; please report this.');
      } else {
        _fail('The robot did not come back yet. Switch it off and on; it will run either the new or the old version.');
      }
    } on OtaException catch (e) {
      _fail(e.message);
    } catch (e) {
      _fail('Update stopped: ${_short(e)}. The robot keeps its current software.');
    } finally {
      _transfer = null;
      await _keepScreenOn(false);
    }
  }

  String get phaseMessage => message;

  // ---------------------------------------------------------------- helpers
  void _set(RobotUpdatePhase p, double v, String m) {
    phase = p;
    progress = v.clamp(0, 1);
    message = m;
    notifyListeners();
  }

  void _fail(String m) {
    phase = RobotUpdatePhase.failed;
    message = m;
    notifyListeners();
  }

  Future<bool> _waitForVersion(String want, String old) async {
    final end = DateTime.now().add(const Duration(seconds: 90));
    var sawDisconnect = false;
    int? seqAtReconnect;
    while (DateTime.now().isBefore(end)) {
      await Future<void>.delayed(const Duration(milliseconds: 400));
      if (!_link.connected) {
        sawDisconnect = true;
        seqAtReconnect = null;
        continue;
      }
      if (!sawDisconnect) continue;
      seqAtReconnect ??= _link.stateSeq;
      if (_link.stateSeq > seqAtReconnect) {
        // a fresh report from the restarted robot
        return _link.firmware == want;
      }
    }
    return false;
  }

  static Future<String> _getText(String url) async {
    final c = HttpClient()..connectionTimeout = const Duration(seconds: 15);
    try {
      final req = await c.getUrl(Uri.parse(url));
      req.headers.set('User-Agent', 'EMOBOX-app');
      req.headers.set('Accept', 'application/vnd.github+json');
      final res = await req.close().timeout(const Duration(seconds: 30));
      if (res.statusCode != 200) throw HttpException('HTTP ${res.statusCode}');
      return await res.transform(utf8.decoder).join().timeout(const Duration(seconds: 30));
    } finally {
      c.close(force: true);
    }
  }

  static Future<Uint8List> _download(String url, int size, void Function(double) onProgress) async {
    final c = HttpClient()..connectionTimeout = const Duration(seconds: 15);
    try {
      final req = await c.getUrl(Uri.parse(url));
      req.headers.set('User-Agent', 'EMOBOX-app');
      req.followRedirects = true;
      req.maxRedirects = 6;
      final res = await req.close().timeout(const Duration(seconds: 30));
      if (res.statusCode != 200) throw OtaException('Download failed (HTTP ${res.statusCode}).');
      final total = size > 0 ? size : res.contentLength;
      final b = BytesBuilder(copy: false);
      await for (final chunk in res.timeout(const Duration(seconds: 30))) {
        b.add(chunk);
        if (b.length > 4 * 1024 * 1024) throw OtaException('The download is far too big for robot firmware.');
        if (total > 0) onProgress(b.length / total);
      }
      return b.toBytes();
    } on TimeoutException {
      throw OtaException('The download stalled. Check the internet connection and try again.');
    } on SocketException {
      throw OtaException('No internet connection.');
    } finally {
      c.close(force: true);
    }
  }

  static Future<void> _keepScreenOn(bool on) async {
    try {
      await _ctl.invokeMethod('keepScreenOn', on);
    } catch (_) {/* iPhone / older app shell: nothing to do */}
  }

  static String _short(Object e) {
    final s = e.toString();
    return s.length > 120 ? '${s.substring(0, 120)}…' : s;
  }
}
