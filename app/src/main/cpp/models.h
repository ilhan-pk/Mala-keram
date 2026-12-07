#pragma once
#include "meshbuilder.h"

namespace jeep {

// Body of the jeep in local space (origin = centre of mass, +Z forward, +X right).
MeshData buildJeepBody();
// One wheel, axis along local X, centred on the origin.
MeshData buildJeepWheel();

}  // namespace jeep
