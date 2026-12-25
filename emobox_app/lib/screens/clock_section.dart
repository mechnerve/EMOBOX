import 'package:flutter/material.dart';

import '../bot_link.dart';
import '../clock_background.dart';
import '../theme.dart';
import '../widgets/clock_face.dart';

/// Settings → Clock: pick how the robot shows the time, with a live preview.
class ClockSection extends StatelessWidget {
  const ClockSection({super.key});

  static const styles = [
    (1, 'Classic', Icons.watch_later_outlined),
    (2, 'Minimal', Icons.radio_button_unchecked),
    (0, 'Digital', Icons.pin_outlined),
    (3, 'Ring', Icons.donut_large),
    (4, 'Eyes', Icons.visibility_outlined),
    (5, 'Rings', Icons.data_usage),
    (6, 'Flip', Icons.view_agenda_outlined),
    (7, 'Roman', Icons.account_balance_outlined),
  ];
  // '' = same colour as the eyes
  static const colours = [
    ('', 'Eyes'),
    ('#FFFFFF', 'White'),
    ('#FFD23F', 'Gold'),
    ('#46FF8C', 'Mint'),
    ('#FF5AA0', 'Pink'),
    ('#FF5A5A', 'Red'),
  ];

  @override
  Widget build(BuildContext context) {
    final link = BotLink.instance;
    final bg = ClockBackground.instance;
    return ListenableBuilder(
      listenable: Listenable.merge([link, bg]),
      builder: (context, _) {
        final k = link.clk;
        final supported = k.isNotEmpty || !link.connected;
        final style = (k['style'] as num?)?.toInt() ?? 1;
        final h24 = k['h24'] as bool? ?? false;
        final sec = k['sec'] as bool? ?? true;
        final date = k['date'] as bool? ?? true;
        final col = (k['col'] as String?) ?? '';
        final eye = rgb(parseHex(link.cfg['col'] as String?, 0x33E0FF));
        final shown = col.isEmpty ? eye : rgb(parseHex(col, 0x33E0FF));
        final digital = style == 0 || style == 3 || style == 4 || style == 5 || style == 6;
        void set(Map<String, dynamic> kv) => link.clockSetting({...kv, 'show': true});

        return GlowCard(
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              Center(
                child: Padding(
                  padding: const EdgeInsets.symmetric(vertical: 8),
                  child: ClockFacePreview(
                      style: style, h24: h24, seconds: sec, date: date, color: shown,
                      background: bg.robotHasPicture || !link.connected ? bg.previewPng : null),
                ),
              ),
              if (!supported)
                const Padding(
                  padding: EdgeInsets.only(top: 4),
                  child: Text('Update the robot to firmware 2.1 to use clock styles.',
                      textAlign: TextAlign.center, style: TextStyle(color: Emo.amber, fontSize: 12)),
                ),
              const SizedBox(height: 12),
              Wrap(
                alignment: WrapAlignment.center,
                spacing: 8,
                runSpacing: 8,
                children: [
                  for (final s in styles)
                    ChoiceChip(
                      avatar: Icon(s.$3, size: 18, color: style == s.$1 ? Colors.black : Emo.muted),
                      label: Text(s.$2),
                      selected: style == s.$1,
                      showCheckmark: false,
                      onSelected: link.connected ? (_) => set({'style': s.$1}) : null,
                    ),
                ],
              ),
              const SizedBox(height: 14),
              const Text('Colour', style: TextStyle(color: Emo.muted, fontSize: 12, fontWeight: FontWeight.w700)),
              const SizedBox(height: 8),
              Row(
                mainAxisAlignment: MainAxisAlignment.spaceBetween,
                children: [
                  for (final cc in colours)
                    _Swatch(
                      color: cc.$1.isEmpty ? eye : rgb(parseHex(cc.$1, 0xFFFFFF)),
                      label: cc.$2,
                      selected: col.toUpperCase() == cc.$1,
                      onTap: link.connected ? () => set({'col': cc.$1}) : null,
                    ),
                ],
              ),
              const SizedBox(height: 6),
              SwitchListTile(
                contentPadding: EdgeInsets.zero,
                title: const Text('24-hour time'),
                subtitle: Text(digital ? '19:30 instead of 7:30 PM' : 'For the digital and ring styles',
                    style: const TextStyle(color: Emo.muted)),
                value: h24,
                onChanged: link.connected && digital ? (v) => set({'h24': v}) : null,
              ),
              SwitchListTile(
                contentPadding: EdgeInsets.zero,
                title: const Text('Seconds'),
                subtitle: const Text('Ticking seconds hand / dot', style: TextStyle(color: Emo.muted)),
                value: sec,
                onChanged: link.connected ? (v) => set({'sec': v}) : null,
              ),
              SwitchListTile(
                contentPadding: EdgeInsets.zero,
                title: const Text('Date'),
                value: date,
                onChanged: link.connected ? (v) => set({'date': v}) : null,
              ),
              const SizedBox(height: 6),
              const Divider(color: Emo.line),
              _PictureControls(bg: bg, link: link),
              const SizedBox(height: 4),
              OutlinedButton.icon(
                onPressed: link.connected ? () => link.send({'c': 'mode', 'v': 'clock'}) : null,
                icon: const Icon(Icons.schedule),
                label: const Text('Show the clock on the robot'),
              ),
            ],
          ),
        );
      },
    );
  }
}

class _Swatch extends StatelessWidget {
  final Color color;
  final String label;
  final bool selected;
  final VoidCallback? onTap;
  const _Swatch({required this.color, required this.label, required this.selected, this.onTap});

  @override
  Widget build(BuildContext context) {
    return InkWell(
      onTap: onTap,
      borderRadius: BorderRadius.circular(24),
      child: Padding(
        padding: const EdgeInsets.all(2),
        child: Column(mainAxisSize: MainAxisSize.min, children: [
          AnimatedContainer(
            duration: const Duration(milliseconds: 180),
            width: 34,
            height: 34,
            decoration: BoxDecoration(
              shape: BoxShape.circle,
              color: color,
              border: Border.all(color: selected ? Colors.white : Colors.transparent, width: 3),
              boxShadow: selected ? [BoxShadow(color: color.withValues(alpha: .6), blurRadius: 12)] : null,
            ),
          ),
          const SizedBox(height: 4),
          Text(label, style: TextStyle(fontSize: 11, color: selected ? Emo.text : Emo.muted)),
        ]),
      ),
    );
  }
}


/// "Clock picture": choose a photo for behind the clock, darken it, remove it.
class _PictureControls extends StatelessWidget {
  const _PictureControls({required this.bg, required this.link});
  final ClockBackground bg;
  final BotLink link;

  @override
  Widget build(BuildContext context) {
    final can = bg.robotSupports && !bg.busy;
    return Column(crossAxisAlignment: CrossAxisAlignment.stretch, children: [
      const SizedBox(height: 6),
      Row(children: [
        const Icon(Icons.wallpaper, color: Emo.cyan, size: 20),
        const SizedBox(width: 10),
        const Expanded(child: Text('Clock picture', style: TextStyle(fontWeight: FontWeight.w700))),
        if (bg.robotHasPicture)
          TextButton(onPressed: can ? bg.remove : null, child: const Text('Remove')),
      ]),
      Text(
        !link.connected
            ? 'Connect to the robot to set a picture behind the clock.'
            : !bg.robotSupports
                ? 'Update the robot to 2.4 (Robot software, below) to use your own picture.'
                : 'Your photo behind the clock (only on the clock screen). It is cropped to a circle and darkened so the time stays easy to read.',
        style: const TextStyle(color: Emo.muted, fontSize: 12),
      ),
      Row(children: [
        const Text('Darken', style: TextStyle(color: Emo.muted, fontSize: 12)),
        Expanded(
          child: Slider(
            value: bg.dim,
            min: 0,
            max: 0.8,
            divisions: 8,
            label: '${(bg.dim * 100).round()} %',
            onChanged: bg.busy ? null : bg.setDim,
          ),
        ),
      ]),
      if (bg.busy) ...[
        ClipRRect(
          borderRadius: BorderRadius.circular(6),
          child: LinearProgressIndicator(value: bg.progress > 0 ? bg.progress : null, minHeight: 6),
        ),
        const SizedBox(height: 6),
      ],
      if (bg.message.isNotEmpty)
        Padding(
          padding: const EdgeInsets.only(bottom: 6),
          child: Text(bg.message, style: const TextStyle(color: Emo.muted, fontSize: 12)),
        ),
      FilledButton.tonalIcon(
        onPressed: can ? bg.chooseAndSend : null,
        icon: const Icon(Icons.photo_library_outlined),
        label: Text(bg.robotHasPicture ? 'Choose another photo' : 'Choose a photo'),
      ),
    ]);
  }
}
