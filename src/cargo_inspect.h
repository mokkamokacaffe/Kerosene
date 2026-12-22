#pragma once
#include "kerosene.h"

namespace cargoTrace {
void addAction(ui::Menu& m);
void mark(Vehicle trailer, unsigned scanId);
void tick(double now);
void reset();
}

namespace cargoInspect {
void build();
void addActions(ui::Menu& m, Vehicle attached);
void reset();
}
