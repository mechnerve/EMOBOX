// EMOBOX app - automatic updates (Android). The work is done in Android code
// (Updater.kt); this class only shows its status and passes on the user's choices.
import 'dart:async';
import 'dart:io' show Platform;

import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';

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
  Future<void> allowInstalls() => _ctl.invokeMethod('openInstallPermission');
}
