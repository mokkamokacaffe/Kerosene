// One lifecycle for Vehicle's built-in tools, including Turn Everything Off and unload.
#include "kerosene.h"

namespace vehicleTools {
void tick(double now) {
    vengine::tick();
    vseats::tick();
    vwindows::tick();
    trailers::tick(now);
    railspawn::tick();
    railway::tick(now);
    vdoors::tick();
    vfinish::tick();
}

void reset() {
    railway::reset();
    vfinish::reset();
    railspawn::reset();
    vdoors::reset();
    vseats::reset();
    vengine::reset();
    vwindows::reset();
    trailers::reset();
}
}  // namespace vehicleTools
