#ifndef FALLOUT_VIBRATION_H_
#define FALLOUT_VIBRATION_H_

namespace fallout {

// CE: The phone's motor: the player's shots and hits (`[touch]
// vibration_combat`) and taps on the interface (`[touch] vibration_buttons`).

enum class VibrationKind {
    // A button of the interface.
    Button,
    // The player shoots or throws.
    Shot,
    // The player shoots a burst.
    Burst,
    // The player's attack does damage.
    Hit,
    // The player is damaged.
    Hurt,
};

// The device has a motor (tablets often don't).
bool vibrationSupported();

// Does nothing when it's off in the settings, there is no motor, or a stronger
// one isn't over yet.
void vibrationPlay(VibrationKind kind);

} // namespace fallout

#endif /* FALLOUT_VIBRATION_H_ */
