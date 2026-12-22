import 'dart:convert';

/// Orders two strings by their UTF-8 bytes, as C++ `std::string` compares
/// them. Dart's [String.compareTo] compares UTF-16 code units, which puts
/// characters above U+FFFF in another place.
int compareUtf8(String a, String b) {
  final left = utf8.encode(a);
  final right = utf8.encode(b);
  final shared = left.length < right.length ? left.length : right.length;
  for (var i = 0; i < shared; i++) {
    final difference = left[i] - right[i];
    if (difference != 0) return difference;
  }
  return left.length - right.length;
}
