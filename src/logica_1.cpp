#pragma once
#include "hitbox.hpp"

namespace handmusic {

struct EdgeTrigger {
    bool  wasInside = false;
    float lastX = 0.f, lastY = 0.f;

    bool update(float x, float y, const Hitbox& hb, float minVel) {
        const float dx = x - lastX, dy = y - lastY;
        const float speed2 = dx*dx + dy*dy;
        const bool inside = (x > hb.left && x < hb.right &&
                             y > hb.top  && y < hb.bottom);
        const bool hit = inside && !wasInside && speed2 > minVel * minVel;
        wasInside = inside;
        lastX = x; lastY = y;
        return hit;
    }

    void resetTracking() { wasInside = false; }  // MediaPipe perdeu a mão
};

} // namespace handmusic