import 'package:material_ui/material_ui.dart';
import 'package:race_presentation_protocol/race_presentation_protocol.dart';

/// Hidden values of a debug-scope stream, one row per crew, laid over the
/// race picture (stage V6). It reads the snapshot only; the painter never
/// sees these values.
class DebugPanel extends StatelessWidget {
  const DebugPanel({super.key, required this.snapshot});

  final PresentationSnapshot snapshot;

  /// Flags shown when the stream marks them true.
  static const flags = [
    'blocked',
    'controlLost',
    'panic',
    'wreck',
    'driverExhausted',
  ];

  static String _number(Object? value, int digits) =>
      value is num ? value.toStringAsFixed(digits) : '–';

  /// The lane, with the lane it changes to.
  static String laneText(CrewPresentation crew) {
    final lane = crew.lane;
    if (lane == null) return '–';
    final target = crew.targetLane;
    return target == null ? '$lane' : '$lane→$target';
  }

  static String flagText(Map<String, Object?> debug) => [
    for (final flag in flags)
      if (debug[flag] == true) flag,
  ].join(', ');

  @override
  Widget build(BuildContext context) {
    final theme = Theme.of(context);
    final style = theme.textTheme.bodySmall!.copyWith(
      fontFeatures: const [FontFeature.tabularFigures()],
    );
    TableRow row(List<String> cells, {bool header = false}) => TableRow(
      children: [
        for (final cell in cells)
          Padding(
            padding: const EdgeInsets.symmetric(horizontal: 6, vertical: 2),
            child: Text(
              cell,
              style: header
                  ? style.copyWith(fontWeight: FontWeight.w600)
                  : style,
            ),
          ),
      ],
    );
    return Material(
      key: const Key('debug-panel'),
      color: theme.colorScheme.surface.withValues(alpha: 0.9),
      elevation: 2,
      borderRadius: BorderRadius.circular(8),
      child: Padding(
        padding: const EdgeInsets.all(8),
        child: Table(
          defaultColumnWidth: const IntrinsicColumnWidth(),
          children: [
            row([
              'экипаж',
              'дорожка',
              'м/с',
              'предел',
              'силы',
              'действие',
              'флаги',
            ], header: true),
            for (final crew in snapshot.crews)
              row([
                crew.crewId,
                laneText(crew),
                crew.speedMps.toStringAsFixed(1),
                _number(crew.debug?['topSpeedMps'], 1),
                _number(crew.debug?['driver.stamina'], 2),
                switch (crew.debug?['action']) {
                  final String action => action,
                  _ => '–',
                },
                flagText(crew.debug ?? const {}),
              ]),
          ],
        ),
      ),
    );
  }
}
