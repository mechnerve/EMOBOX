/// The leg check as a plain state machine (no Flutter), so it can be unit tested.
///
/// Joints: 0 left hip (GPIO1), 1 right hip (GPIO10), 2 left ankle (GPIO20),
/// 3 right ankle (GPIO21). Robot tests: 0..3 one joint, 4 both hips,
/// 5 both ankles, 6 two steps forward.
library;

class Answer {
  const Answer(this.id, this.label, {this.primary = false, this.needsWatch = true});
  final String id;
  final String label;
  final bool primary;
  final bool needsWatch; // disabled while the robot is still moving
}

class CheckStep {
  const CheckStep(this.title, this.body, this.answers, {this.testIndex});
  final String title;
  final String body;
  final List<Answer> answers;
  final int? testIndex; // robot test to run for this step (null = none)
}

class LegCheck {
  static const names = ['Left hip', 'Right hip', 'Left ankle', 'Right ankle'];
  static const pins = [1, 10, 20, 21];
  static const wiring = 'left hip GPIO1, right hip GPIO10, left ankle GPIO20, right ankle GPIO21';

  // stages: 0 intro, 1..4 joints, 5 both hips, 6 both ankles, 7 walk, 8 passed, 9 failed
  int stage = 0;
  int _flips = 0; // reverse attempts on the current pair / walk step
  final List<String> problems = [];

  bool get passed => stage == 8;
  bool get failed => stage == 9;
  double get progress => passed ? 1.0 : stage.clamp(0, 8) / 8;

  void reset() {
    stage = 0;
    _flips = 0;
    problems.clear();
  }

  CheckStep get step {
    if (stage == 0) {
      return const CheckStep(
        'Check the legs',
        'Stand the robot on a table, facing you, with room around it. Keep a hand near it so it '
            'cannot fall.\n\nThe robot moves one joint at a time and its screen shows which. '
            'Tell the app what you see. About a minute.',
        [Answer('start', 'Start', primary: true, needsWatch: false)],
      );
    }
    if (stage >= 1 && stage <= 4) {
      final j = stage - 1;
      final hip = j < 2;
      final side = j.isEven ? 'left' : 'right';
      final yours = j.isEven ? 'right' : 'left';
      return CheckStep(
        '$stage of 7: ${names[j]}',
        hip
            ? 'Watch the robot\'s own $side leg: the one on YOUR $yours as it faces you (it glows on '
                'its screen). The whole foot should swing toes-left, toes-right, three times. '
                'Nothing else should move.'
            : 'Watch the robot\'s own $side foot: the one on YOUR $yours as it faces you. '
                'It should tilt side to side (one edge up, then the other), three times. '
                'Nothing else should move.',
        const [
          Answer('ok', 'Yes, exactly that moved', primary: true),
          Answer('other', 'Something else moved'),
          Answer('none', 'Nothing moved'),
        ],
        testIndex: j,
      );
    }
    if (stage == 5) {
      return const CheckStep(
        '5 of 7: Both hips together',
        'Both feet turn at the same time. They should turn the SAME way and stay parallel, '
            'like a car\'s front wheels.',
        [
          Answer('ok', 'Yes, they stayed parallel', primary: true),
          Answer('bad', 'No, they turned opposite ways (toes in or out)'),
        ],
        testIndex: 4,
      );
    }
    if (stage == 6) {
      return const CheckStep(
        '6 of 7: Both ankles together',
        'Both ankles tilt at the same time. The body should lean to one side with both feet '
            'tilting the SAME way.',
        [
          Answer('ok', 'Yes, both tilted the same way', primary: true),
          Answer('bad', 'No, they tilted opposite ways (the body went up)'),
        ],
        testIndex: 5,
      );
    }
    if (stage == 7) {
      return const CheckStep(
        '7 of 7: Two small steps',
        'The robot takes two slow steps forward. The front is the side with the screen.',
        [
          Answer('ok', 'It moved forward', primary: true),
          Answer('back', 'It moved backwards'),
          Answer('turn', 'It turned or went sideways'),
          Answer('none', 'It did not move'),
        ],
        testIndex: 6,
      );
    }
    if (passed) {
      return const CheckStep(
        'All four legs are good',
        'Walking and dancing are unlocked. The directions are saved on the robot, so you only '
            'need to do this again if you rebuild or rewire the legs.',
        [],
      );
    }
    return const CheckStep(
      'Fix the legs first',
      'Walking and dancing stay locked until the check passes, so the robot does not fall. '
          'Fix the items below, then check again.',
      [],
    );
  }

  /// Applies an answer. Returns robot commands to send (direction fixes).
  /// [rev] is the robot's current reverse flags (0/1 per servo).
  List<Map<String, dynamic>> answer(Answer a, List<int> rev) {
    final out = <Map<String, dynamic>>[];
    if (stage == 0) {
      stage = 1;
    } else if (stage >= 1 && stage <= 4) {
      final j = stage - 1;
      if (a.id == 'none') {
        problems.add('${names[j]} did not move. Check its plug is on pin GPIO${pins[j]} the right way '
            'round (brown wire to GND), the horn screw is tight on the servo shaft, and the leg is not '
            'jammed. If it still does not move, the servo is dead: fit a spare.');
      } else if (a.id == 'other') {
        problems.add('When the robot moved the ${names[j].toLowerCase()} (GPIO${pins[j]}), a different '
            'part moved: plugs are swapped. Wire them: $wiring.');
      }
      stage++;
      if (stage == 5 && problems.isNotEmpty) stage = 9; // pair tests need four working joints
    } else if (stage == 5 || stage == 6) {
      final servo = stage == 5 ? 1 : 3; // flip the right-hand one
      if (a.id == 'ok') {
        stage++;
        _flips = 0;
      } else if (_flips == 0) {
        _flips = 1;
        out.add({'c': 'servodir', 'i': servo, 'rev': servo < rev.length ? rev[servo] == 0 : true});
      } else {
        // flipping did not help: put it back and stop
        out.add({'c': 'servodir', 'i': servo, 'rev': servo < rev.length ? rev[servo] == 0 : false});
        problems.add('Even after reversing it, the ${stage == 5 ? 'hips' : 'ankles'} do not move together. '
            'Usually a servo horn is fitted at a wrong angle or slipping. Refit it with the leg straight '
            'while the robot stands, tighten the screw, then check again.');
        stage = 9;
      }
    } else if (stage == 7) {
      if (a.id == 'ok') {
        stage = 8;
      } else if (a.id == 'back' && _flips == 0) {
        _flips = 1; // both hips the other way round turns walking around
        for (final i in [0, 1]) {
          out.add({'c': 'servodir', 'i': i, 'rev': i < rev.length ? rev[i] == 0 : true});
        }
      } else if (a.id == 'turn') {
        problems.add('It walks but curves to one side. Most often a servo horn slips under the weight '
            '(tighten its screw), a foot slides on the table (stick rubber or TPU pads under the feet), '
            'or the legs are not straight when standing (fix with Leg calibration). Then check again.');
        stage = 9;
      } else {
        problems.add(a.id == 'back'
            ? 'It still walks backwards after reversing the hips. Check the hips are not swapped ($wiring).'
            : 'It did not step. The supply may be too weak for walking: charge the battery and check '
                'the boost converter gives 5 V. Then check again.');
        stage = 9;
      }
    }
    return out;
  }
}
