// EMOBOX app - look and feel: dark background, cyan glow like the robot's eyes.
import 'package:flutter/material.dart';

class Emo {
  static const bg = Color(0xFF05080C);
  static const surface = Color(0xFF0D131A);
  static const surface2 = Color(0xFF141C25);
  static const line = Color(0xFF1E2A36);
  static const cyan = Color(0xFF33E0FF);
  static const pink = Color(0xFFFF5AA0);
  static const green = Color(0xFF46FF8C);
  static const amber = Color(0xFFFFC83C);
  static const red = Color(0xFFFF5A5A);
  static const text = Color(0xFFE8F1F7);
  static const muted = Color(0xFF8A9AAA);

  static ThemeData theme() {
    final scheme = ColorScheme.fromSeed(
      seedColor: cyan,
      brightness: Brightness.dark,
    ).copyWith(primary: cyan, onPrimary: Colors.black, surface: surface, error: red);
    final base = ThemeData(useMaterial3: true, colorScheme: scheme, brightness: Brightness.dark);
    return base.copyWith(
      scaffoldBackgroundColor: bg,
      appBarTheme: const AppBarTheme(
        backgroundColor: bg,
        surfaceTintColor: Colors.transparent,
        elevation: 0,
        centerTitle: false,
        titleTextStyle: TextStyle(fontSize: 22, fontWeight: FontWeight.w800, letterSpacing: 1.5, color: text),
      ),
      cardTheme: CardThemeData(
        color: surface,
        elevation: 0,
        margin: EdgeInsets.zero,
        shape: RoundedRectangleBorder(
          borderRadius: BorderRadius.circular(22),
          side: const BorderSide(color: line),
        ),
      ),
      navigationBarTheme: NavigationBarThemeData(
        backgroundColor: surface,
        indicatorColor: cyan.withValues(alpha: 0.18),
        surfaceTintColor: Colors.transparent,
        labelTextStyle: WidgetStateProperty.resolveWith(
          (s) => TextStyle(
            fontSize: 12,
            fontWeight: s.contains(WidgetState.selected) ? FontWeight.w700 : FontWeight.w500,
            color: s.contains(WidgetState.selected) ? cyan : muted,
          ),
        ),
        iconTheme: WidgetStateProperty.resolveWith(
          (s) => IconThemeData(color: s.contains(WidgetState.selected) ? cyan : muted),
        ),
      ),
      sliderTheme: const SliderThemeData(
        activeTrackColor: cyan,
        thumbColor: cyan,
        inactiveTrackColor: line,
        trackHeight: 6,
        overlayColor: Color(0x2233E0FF),
      ),
      switchTheme: SwitchThemeData(
        thumbColor: WidgetStateProperty.resolveWith((s) => s.contains(WidgetState.selected) ? Colors.black : muted),
        trackColor: WidgetStateProperty.resolveWith((s) => s.contains(WidgetState.selected) ? cyan : surface2),
        trackOutlineColor: WidgetStateProperty.all(line),
      ),
      chipTheme: base.chipTheme.copyWith(
        backgroundColor: surface2,
        selectedColor: cyan.withValues(alpha: 0.22),
        side: const BorderSide(color: line),
        shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(14)),
        labelStyle: const TextStyle(color: text, fontWeight: FontWeight.w600),
      ),
      filledButtonTheme: FilledButtonThemeData(
        style: FilledButton.styleFrom(
          backgroundColor: cyan,
          foregroundColor: Colors.black,
          padding: const EdgeInsets.symmetric(horizontal: 22, vertical: 16),
          shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(16)),
          textStyle: const TextStyle(fontWeight: FontWeight.w800, letterSpacing: 0.4),
        ),
      ),
      outlinedButtonTheme: OutlinedButtonThemeData(
        style: OutlinedButton.styleFrom(
          foregroundColor: text,
          side: const BorderSide(color: line),
          padding: const EdgeInsets.symmetric(horizontal: 18, vertical: 14),
          shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(16)),
        ),
      ),
      listTileTheme: const ListTileThemeData(iconColor: muted, textColor: text),
      dividerTheme: const DividerThemeData(color: line, space: 1),
      snackBarTheme: SnackBarThemeData(
        backgroundColor: surface2,
        contentTextStyle: const TextStyle(color: text),
        behavior: SnackBarBehavior.floating,
        shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(14)),
      ),
    );
  }
}

/// A rounded panel with an optional soft glow.
class GlowCard extends StatelessWidget {
  final Widget child;
  final EdgeInsetsGeometry padding;
  final Color? glow;
  const GlowCard({super.key, required this.child, this.padding = const EdgeInsets.all(18), this.glow});

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: padding,
      decoration: BoxDecoration(
        color: Emo.surface,
        borderRadius: BorderRadius.circular(22),
        border: Border.all(color: glow?.withValues(alpha: 0.45) ?? Emo.line),
        boxShadow: glow == null ? null : [BoxShadow(color: glow!.withValues(alpha: 0.18), blurRadius: 24, spreadRadius: 1)],
      ),
      child: child,
    );
  }
}

/// Small section heading.
class SectionTitle extends StatelessWidget {
  final String text;
  final Widget? trailing;
  const SectionTitle(this.text, {super.key, this.trailing});

  @override
  Widget build(BuildContext context) {
    return Padding(
      padding: const EdgeInsets.fromLTRB(4, 22, 4, 10),
      child: Row(children: [
        Text(text.toUpperCase(),
            style: const TextStyle(color: Emo.muted, fontSize: 12, fontWeight: FontWeight.w800, letterSpacing: 1.6)),
        const Spacer(),
        if (trailing != null) trailing!,
      ]),
    );
  }
}

Color rgb(int c) => Color(0xFF000000 | (c & 0xFFFFFF));
String hexColor(int c) => '#${(c & 0xFFFFFF).toRadixString(16).padLeft(6, '0').toUpperCase()}';
int parseHex(String? s, int fallback) {
  if (s == null) return fallback;
  return int.tryParse(s.replaceFirst('#', ''), radix: 16) ?? fallback;
}
