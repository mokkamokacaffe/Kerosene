#pragma once
#include "kerosene.h"

namespace spooner {
bool cargoBounds(uint64_t model, Vector3& lo, Vector3& hi);
Vector3 cargoRotation(Entity carrier, Entity object);
}

namespace cargoTrace {
void addAction(ui::Menu& m);
void mark(Vehicle trailer, unsigned scanId);
void tick(double now);
void reset();
}

namespace trailers {
bool canEditCargo(Vehicle trailer);
bool inVisualLoad(Entity object);
void adoptCargo(Object previous, Object replacement, uint64_t model);
void discardCargo(Object object, uint64_t model);
}

namespace cargoInspect {
void addLink(ui::Menu& m, Vehicle trailer);
bool placeLoad(Vehicle trailer, uint64_t key, int& count, std::vector<Vector3>& positions);
void tick();
void build();
void existingLink(ui::Menu& m, Vehicle attached);
void addActions(ui::Menu& m, Vehicle attached);
void reset();
}
