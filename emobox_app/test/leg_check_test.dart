// Leg check state machine: finds dead / swapped / reversed servos, fixes
// directions itself, and only passes when every step is good.
import 'package:emobox_app/screens/leg_check_logic.dart';
import 'package:flutter_test/flutter_test.dart';

Answer pick(LegCheck c, String id) => c.step.answers.firstWhere((a) => a.id == id);

void main() {
  test('all good: passes, sends no fixes, tests run in order', () {
    final c = LegCheck();
    final tests = <int?>[];
    final sent = <Map<String, dynamic>>[];
    sent.addAll(c.answer(pick(c, 'start'), [0, 0, 0, 0]));
    while (!c.passed && !c.failed) {
      tests.add(c.step.testIndex);
      sent.addAll(c.answer(pick(c, 'ok'), [0, 0, 0, 0]));
    }
    expect(c.passed, isTrue);
    expect(sent, isEmpty);
    expect(tests, [0, 1, 2, 3, 4, 5, 6]);
    expect(c.problems, isEmpty);
  });

  test('a joint that does not move fails the check with the pin to look at', () {
    final c = LegCheck()..answer(const Answer('start', ''), [0, 0, 0, 0]);
    c.answer(pick(c, 'none'), [0, 0, 0, 0]); // left hip dead
    for (int i = 0; i < 3; i++) {
      c.answer(pick(c, 'ok'), [0, 0, 0, 0]);
    }
    expect(c.failed, isTrue);
    expect(c.problems.single, contains('GPIO1'));
  });

  test('swapped plugs are reported with the wiring', () {
    final c = LegCheck()..answer(const Answer('start', ''), [0, 0, 0, 0]);
    c.answer(pick(c, 'ok'), [0, 0, 0, 0]);
    c.answer(pick(c, 'ok'), [0, 0, 0, 0]);
    c.answer(pick(c, 'other'), [0, 0, 0, 0]); // left ankle -> something else
    c.answer(pick(c, 'ok'), [0, 0, 0, 0]);
    expect(c.failed, isTrue);
    expect(c.problems.single, contains('GPIO20'));
    expect(c.problems.single, contains('right ankle GPIO21'));
  });

  test('hips turning opposite ways: right hip reversed, re-tested, then passes', () {
    final c = LegCheck()..answer(const Answer('start', ''), [0, 0, 0, 0]);
    for (int i = 0; i < 4; i++) {
      c.answer(pick(c, 'ok'), [0, 0, 0, 0]);
    }
    expect(c.step.testIndex, 4);
    final fix = c.answer(pick(c, 'bad'), [0, 0, 0, 0]);
    expect(fix, [
      {'c': 'servodir', 'i': 1, 'rev': true}
    ]);
    expect(c.step.testIndex, 4, reason: 'same step again after the fix');
    c.answer(pick(c, 'ok'), [0, 1, 0, 0]);
    expect(c.step.testIndex, 5);
  });

  test('reversing does not help: puts it back and fails with advice', () {
    final c = LegCheck()..answer(const Answer('start', ''), [0, 0, 0, 0]);
    for (int i = 0; i < 5; i++) {
      c.answer(pick(c, 'ok'), [0, 0, 0, 0]);
    }
    expect(c.step.testIndex, 5); // ankles
    expect(c.answer(pick(c, 'bad'), [0, 0, 0, 0]), [
      {'c': 'servodir', 'i': 3, 'rev': true}
    ]);
    expect(c.answer(pick(c, 'bad'), [0, 0, 0, 1]), [
      {'c': 'servodir', 'i': 3, 'rev': false}
    ]);
    expect(c.failed, isTrue);
    expect(c.problems.single, contains('horn'));
  });

  test('walking backwards flips both hips once, curving fails', () {
    final c = LegCheck()..answer(const Answer('start', ''), [0, 0, 0, 0]);
    for (int i = 0; i < 6; i++) {
      c.answer(pick(c, 'ok'), [0, 0, 0, 0]);
    }
    expect(c.step.testIndex, 6);
    expect(c.answer(pick(c, 'back'), [0, 0, 0, 0]), [
      {'c': 'servodir', 'i': 0, 'rev': true},
      {'c': 'servodir', 'i': 1, 'rev': true},
    ]);
    c.answer(pick(c, 'turn'), [1, 1, 0, 0]);
    expect(c.failed, isTrue);
    expect(c.problems.single, contains('curves'));
    c.reset();
    expect(c.stage, 0);
    expect(c.problems, isEmpty);
  });
}
