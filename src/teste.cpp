#include "logica_1.hpp"
using motor_audio::EdgeTrigger;
using motor_audio::Hitbox;

EdgeTrigger trigger;   // membro do Instrumento

// dentro do loop:
if (validHand) {
    if (trigger.update(x, y, hitbox, minVelocityThreshold))
        sfmlSound.play();
} else {
    trigger.resetTracking();
}