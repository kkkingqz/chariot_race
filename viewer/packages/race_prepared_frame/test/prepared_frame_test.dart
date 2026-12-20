import 'package:race_prepared_frame/race_prepared_frame.dart';
import 'package:test/test.dart';

void main() {
  test('colour alpha and bounds size', () {
    expect(const Argb(0x80112233).alpha, 0x80);
    const bounds = Bounds(-2, -1, 8, 4);
    expect(bounds.width, 10);
    expect(bounds.height, 5);
  });

  test('points compare by value', () {
    expect(const Point(1, 2), const Point(1, 2));
    expect(const Point(1, 2) == const Point(2, 1), isFalse);
  });
}
