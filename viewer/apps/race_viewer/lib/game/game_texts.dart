import 'package:race_presentation_protocol/race_presentation_protocol.dart';
import 'package:race_presentation_protocol/race_session.dart';

/// Russian words of the game window (stage G4). Unknown IDs fall back to the
/// ID itself, so a new action or effect still shows up.
abstract final class GameTexts {
  static String section(SectionKind kind) => switch (kind) {
    SectionKind.straight => 'прямая',
    SectionKind.turn => 'поворот',
    SectionKind.rough => 'неровный участок',
    SectionKind.obstacle => 'препятствие',
    SectionKind.narrow => 'сужение',
  };

  static String state(CrewState state) => switch (state) {
    CrewState.racing => 'в заезде',
    CrewState.finished => 'финишировал',
    CrewState.dnf => 'сошёл',
    CrewState.withdrawn => 'снят',
    CrewState.incapacitated => 'выбыл',
  };

  static const _badges = {
    'contact': 'контакт',
    'refused': 'лошадь отказалась',
    'injury': 'травма',
    'exhausted': 'возница без сил',
    'component_damage': 'снаряжение повреждено',
  };

  static String badge(String id) => _badges[id] ?? id;

  static const _actions = {
    'accelerate': 'Ускориться',
    'hold_pace': 'Держать темп',
    'restrain': 'Придержать',
    'focus_control': 'Сосредоточиться на управлении',
    'overtake': 'Обгон',
    'block': 'Закрыть дорогу',
    'avoid': 'Уклониться',
    'safe_line': 'Безопасная линия',
    'cut_in': 'Подрезать',
    'press': 'Толкнуть',
    'strike': 'Удар хлыстом',
  };

  static String action(String id) => _actions[id] ?? id;

  static const _requirements = {
    'not_changing_lane': 'идёт перестроение',
    'lane_inside_open': 'внутренняя дорожка закрыта',
    'lane_outside_open': 'внешняя дорожка закрыта',
    'rival_ahead_close': 'впереди никого близко',
    'rival_behind_close': 'сзади никого близко',
    'hazard_ahead': 'впереди нет опасности',
    'risky_signal': 'нет рискованного сигнала',
    'rival_beside': 'рядом никого',
  };

  /// Why an option is closed: the requirement that does not hold.
  static String requirement(String id) => _requirements[id] ?? id;

  static String signal(OwnerSignal signal) => switch (signal) {
    OwnerSignal.push => 'Гнать',
    OwnerSignal.hold => 'Держать',
    OwnerSignal.careful => 'Осторожно',
    OwnerSignal.none => 'Снять сигнал',
    OwnerSignal.withdraw => 'Снять с заезда',
  };

  static String pause(PauseReason reason) => switch (reason) {
    PauseReason.step => 'шаг выполнен',
    PauseReason.decision => 'ждёт решения',
    PauseReason.completed => 'заезд завершён',
    PauseReason.faulted => 'заезд остановлен сбоем',
  };

  /// A log line for an effect; null for effects the log leaves out (lane
  /// changes and the like are seen on the map).
  static String? effect(
    PresentationEffect effect,
    String Function(String) name,
  ) {
    final subjects = effect.subjects.map(name).toList();
    final a = subjects.isEmpty ? '' : subjects.first;
    final b = subjects.length > 1 ? subjects[1] : '';
    return switch (effect.effectId) {
      'started' => 'Старт!',
      'pass_completed' => 'Обгон: $a → $b',
      'contact' => b.isEmpty ? '$a: контакт' : 'Контакт: $a и $b',
      'horse_refused' => '$a: лошадь отказалась',
      'injury_sustained' => '$a: травма',
      'component_failure' => '$a: поломка снаряжения',
      'crew_withdrawn' => '$a снят с заезда',
      'finish_crossed' => '$a финишировал',
      'completed' => 'Заезд завершён${a.isEmpty ? '' : ', первым $a'}',
      'control_lost' => '$a теряет управление',
      'control_regained' => '$a снова управляет',
      'crew_wrecked' => '$a: авария',
      'aggression' => b.isEmpty ? 'Атака: $a' : 'Атака: $a → $b',
      'dodged' => '$a уклоняется',
      'crew_riderless' => '$a: колесница без возницы',
      'crew_left_track' => '$a сходит с трассы',
      'obstacle_cleared' => '$a проходит препятствие',
      'lane_change_failed' => '$a: перестроение не удалось',
      _ => null,
    };
  }

  static String rejection(SessionRejected rejected) {
    final reason = switch (rejected.reason) {
      'decision_pending' => 'сначала нужно решение',
      'no_race' => 'заезда нет',
      'action_unavailable' => 'действие сейчас недоступно',
      'crew_not_racing' => 'экипаж не в заезде',
      'already_answered' => 'решение уже принято',
      'invalid_setup' => 'выбор заезда не подходит',
      _ => rejected.reason,
    };
    final details = rejected.issues.isEmpty
        ? ''
        : ': ${rejected.issues.join('; ')}';
    return 'Не принято (${rejected.cmd}): $reason$details';
  }
}
