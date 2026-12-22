// EMOBOX companion app
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';

import 'bot_link.dart';
import 'notif_forwarder.dart';
import 'screens/connect_screen.dart';
import 'screens/home_shell.dart';
import 'theme.dart';

void main() async {
  WidgetsFlutterBinding.ensureInitialized();
  SystemChrome.setSystemUIOverlayStyle(const SystemUiOverlayStyle(
    statusBarColor: Colors.transparent,
    statusBarIconBrightness: Brightness.light,
    systemNavigationBarColor: Emo.surface,
    systemNavigationBarIconBrightness: Brightness.light,
  ));
  await NotifForwarder.instance.init();
  runApp(const EmoboxApp());
}

class EmoboxApp extends StatelessWidget {
  const EmoboxApp({super.key});

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: 'EMOBOX',
      debugShowCheckedModeBanner: false,
      theme: Emo.theme(),
      home: ListenableBuilder(
        listenable: BotLink.instance,
        builder: (context, _) => AnimatedSwitcher(
          duration: const Duration(milliseconds: 350),
          child: BotLink.instance.hasRobot && BotLink.instance.status != LinkStatus.connecting
              ? const HomeShell(key: ValueKey('home'))
              : const ConnectScreen(key: ValueKey('connect')),
        ),
      ),
    );
  }
}
