// EMOBOX app - automatic updates (Android). The work is done in Android code
// (Updater.kt); this class only shows its status and passes on the user's choices.
import 'dart:async';
import 'dart:io' show Platform;

import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'package:permission_handler/permission_handler.dart';
import 'package:shared_preferences/shared_preferences.dart';

class AppUpdates extends ChangeNotifier {
  AppUpdates._();
  static final AppUpdates instance = AppUpdates._();
  static const _ctl = MethodChannel('emobox/notif_control');

  final bool supported = Platform.isAndroid;
  bool enabled = true;
  bool canInstall = false;
  bool ready = false;
  String status = '';
  int build = 0;
  int progress = -1; // download %, -1 = not downloading
  Timer? _poll;

  Future<void> refresh() async {
    if (!supported) return;
    try {
      final m = Map<String, dynamic>.from(await _ctl.invokeMethod('updateInfo') as Map);
      enabled = m['enabled'] as bool? ?? true;
      canInstall = m['canInstall'] as bool? ?? false;
      ready = m['ready'] as bool? ?? false;
      status = m['status'] as String? ?? '';
      build = (m['build'] as num?)?.toInt() ?? 0;
      progress = (m['progress'] as num?)?.toInt() ?? -1;
      notifyListeners();
    } catch (e) {
      debugPrint('update info failed: $e');
    }
  }

  /// Refresh every 2 s while a screen that shows the status is open.
  void watch(bool on) {
    _poll?.cancel();
    if (on) _poll = Timer.periodic(const Duration(seconds: 2), (_) => refresh());
  }

  Future<void> setEnabled(bool v) async {
    await _ctl.invokeMethod('setAutoUpdate', v);
    await refresh();
  }

  Future<void> checkNow() async {
    await _ctl.invokeMethod('checkUpdate');
    await refresh();
  }

  Future<void> installNow() => _ctl.invokeMethod('installUpdate');

  /// Android 13+: ask once for notifications, so phones that need a tap to
  /// install an update can show "tap to install" while the app is closed.
  Future<void> askNotificationsOnce() async {
    if (!supported) return;
    try {
      final p = await SharedPreferences.getInstance();
      if (p.getBool('asked_notif') ?? false) return;
      await p.setBool('asked_notif', true);
      if (!await Permission.notification.isGranted) await Permission.notification.request();
    } catch (_) {}
  }
  Future<void> allowInstalls() => _ctl.invokeMethod('openInstallPermission');
}
