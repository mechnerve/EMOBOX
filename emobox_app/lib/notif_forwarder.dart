// EMOBOX app - notification forwarding settings (Android only).
//
// The forwarding itself runs in Android code (EmoNotifListener + RobotLink):
// it keeps its own Bluetooth link to the robot and works even when this app
// is closed or swiped away. This class only saves the user's choices and hands
// them to that background service. iPhone does not allow reading other apps'
// notifications.
import 'dart:async';
import 'dart:convert';
import 'dart:io' show Platform;

import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'package:shared_preferences/shared_preferences.dart';

import 'bot_link.dart';

class KnownApp {
  final String pkg, label, icon;
  const KnownApp(this.pkg, this.label, this.icon);
}

const knownApps = <KnownApp>[
  KnownApp('com.whatsapp', 'WhatsApp', 'W'),
  KnownApp('com.whatsapp.w4b', 'WhatsApp Business', 'W'),
  KnownApp('com.instagram.android', 'Instagram', 'I'),
  KnownApp('com.google.android.gm', 'Gmail', 'M'),
  KnownApp('com.google.android.apps.messaging', 'Messages', 'S'),
  KnownApp('com.google.android.dialer', 'Phone calls', 'C'),
  KnownApp('com.android.dialer', 'Phone calls (other)', 'C'),
  KnownApp('org.telegram.messenger', 'Telegram', 'T'),
  KnownApp('com.snapchat.android', 'Snapchat', 'S'),
  KnownApp('com.google.android.youtube', 'YouTube', 'Y'),
  KnownApp('com.google.android.calendar', 'Calendar', 'D'),
  KnownApp('com.google.android.deskclock', 'Alarms & timers', 'A'),
];

class NotifForwarder extends ChangeNotifier {
  NotifForwarder._();
  static final NotifForwarder instance = NotifForwarder._();

  static const _events = EventChannel('emobox/notifications');
  static const _ctl = MethodChannel('emobox/notif_control');

  bool supported = Platform.isAndroid;
  bool permissionGranted = false;
  bool batteryUnrestricted = true;
  bool enabled = false; // forward at all
  bool otherApps = false; // forward apps not in the list
  Set<String> allowed = {'com.whatsapp', 'com.google.android.gm', 'com.google.android.dialer'};
  String robotAddress = '';
  String lastForwarded = '';

  StreamSubscription<dynamic>? _sub;

  Future<void> init() async {
    final p = await SharedPreferences.getInstance();
    enabled = p.getBool('fw_enabled') ?? false;
    otherApps = p.getBool('fw_other') ?? false;
    allowed = (p.getStringList('fw_allowed') ?? allowed.toList()).toSet();
    robotAddress = p.getString('last_bot') ?? '';
    await refreshPermission();
    if (supported) {
      _sub ??= _events.receiveBroadcastStream().listen((dynamic e) {
        final m = Map<String, dynamic>.from(e as Map);
        if (m['sent'] != null) {
          lastForwarded = m['sent'] as String;
          notifyListeners();
        }
      }, onError: (Object e) => debugPrint('notif stream error: $e'));
      await _pushToAndroid();
    }
    notifyListeners();
  }

  Future<void> refreshPermission() async {
    if (!supported) return;
    try {
      permissionGranted = await _ctl.invokeMethod<bool>('isEnabled') ?? false;
      batteryUnrestricted = await _ctl.invokeMethod<bool>('batteryUnrestricted') ?? true;
    } catch (_) {
      permissionGranted = false;
    }
    notifyListeners();
  }

  Future<void> openPermissionSettings() async {
    if (supported) await _ctl.invokeMethod('openSettings');
  }

  Future<void> openBatterySettings() async {
    if (supported) await _ctl.invokeMethod('openBatterySettings');
  }

  Future<void> setEnabled(bool v) async {
    enabled = v;
    await _save();
  }

  Future<void> setOtherApps(bool v) async {
    otherApps = v;
    await _save();
  }

  Future<void> setAllowed(String pkg, bool v) async {
    v ? allowed.add(pkg) : allowed.remove(pkg);
    await _save();
  }

  /// Status of the background link (the one that works with the app closed).
  Future<String> backgroundStatus() async {
    if (!supported) return 'not available on iPhone';
    try {
      return await _ctl.invokeMethod<String>('linkStatus') ?? '?';
    } catch (e) {
      return 'unknown';
    }
  }

  /// Sends a test notification through the background link (not the app's own link).
  Future<void> testBackground() async {
    if (supported) await _ctl.invokeMethod('testNative');
  }

  /// Called by BotLink after connecting to (or forgetting) a robot.
  Future<void> setRobotAddress(String addr) async {
    robotAddress = addr;
    await _pushToAndroid();
  }

  Future<void> _save() async {
    final p = await SharedPreferences.getInstance();
    await p.setBool('fw_enabled', enabled);
    await p.setBool('fw_other', otherApps);
    await p.setStringList('fw_allowed', allowed.toList());
    await _pushToAndroid();
    notifyListeners();
  }

  /// Hand everything the background service needs to the Android side.
  Future<void> _pushToAndroid() async {
    if (!supported) return;
    try {
      await _ctl.invokeMethod('setConfig', {
        'addr': robotAddress,
        'enabled': enabled,
        'other': otherApps,
        'allowed': allowed.toList(),
        'labels': {for (final a in knownApps) a.pkg: '${a.label}|${a.icon}'},
      });
    } catch (e) {
      debugPrint('setConfig failed: $e');
    }
  }

  /// "Send test" button: goes through the app's own link (works on iPhone too).
  Future<void> sendToRobot(String app, String title, String text, String icon) async {
    final link = BotLink.instance;
    var msg = _ascii(text);
    Map<String, dynamic> build() => {
          'c': 'notify',
          'app': _cut(_ascii(app), 22),
          'title': _cut(_ascii(title), 38),
          'msg': _cut(msg, 110),
          'icon': _ascii(icon).isEmpty ? '!' : _ascii(icon)[0],
        };
    while (utf8.encode(jsonEncode(build())).length > link.maxPayload && msg.length > 4) {
      msg = msg.substring(0, msg.length - 8 < 4 ? 4 : msg.length - 8);
    }
    await link.send(build());
  }

  static String _ascii(String s) {
    final b = StringBuffer();
    for (final r in s.runes) {
      if (r == 10 || r == 13 || r == 9) {
        b.write(' ');
      } else if (r >= 32 && r < 127) {
        b.writeCharCode(r);
      } else if (r == 0x2018 || r == 0x2019) {
        b.write("'");
      } else if (r == 0x201C || r == 0x201D) {
        b.write('"');
      } else if (r >= 0x1F000) {
        // emoji: drop
      } else {
        b.write('?');
      }
    }
    return b.toString().replaceAll(RegExp(r'\s+'), ' ').trim();
  }

  static String _cut(String s, int n) => s.length <= n ? s : '${s.substring(0, n - 2)}..';
}
