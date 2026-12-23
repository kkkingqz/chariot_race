/// race-session/1 (stage G3, ADR-0020): the commands a game window sends to
/// `race-cli serve` and the window's side of the session
/// (docs/contracts/SESSION.md). Pure Dart; starts no process itself.
library;

export 'src/session/game_session.dart';
export 'src/session/session_messages.dart';
