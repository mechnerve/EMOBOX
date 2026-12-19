// EMOBOX companion app
import 'package:flutter/material.dart';

import 'bot_link.dart';
import 'notif_forwarder.dart';
import 'screens/connect_screen.dart';
import 'screens/home_screen.dart';

void main() async {
  WidgetsFlutterBinding.ensureInitialized();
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
      theme: ThemeData(
        useMaterial3: true,
        brightness: Brightness.dark,
        colorSchemeSeed: const Color(0xFF33E0FF),
      ),
      home: ListenableBuilder(
        listenable: BotLink.instance,
        builder: (context, _) =>
            BotLink.instance.connected ? const HomeScreen() : const ConnectScreen(),
      ),
    );
  }
}
