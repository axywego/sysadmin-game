#pragma once
#include "core.hpp"
// Real table slabs, housings and rack members only. Empty space below a desk
// is not marked solid; a shallow inset on the target's own face is allowed.
bool plugSightBlocked(Vector3 eye,Vector3 contact,float tolerance=.027f);
void resetPlugVisibility();
int plugVisibilityTests();
