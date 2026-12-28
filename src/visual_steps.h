#pragma once

#include "render_workers.h"
#include "m_fixed.h"

// One scalar program per eligible transition. Only exact input matches
// may commit. Never retain an actor, an expression tree or a GC link.
struct VisualStep
{
	double delta;
	fixed_t scale, alpha, fade;
	fixed_t nextScale, nextAlpha;

	bool Evaluate()
	{
		const double value = (double(scale) / FRACUNIT + delta) * FRACUNIT;
		if (!(value >= FIXED_MIN && value <= FIXED_MAX) || alpha <= fade || fade <= 0)
			return false;
		nextScale = fixed_t(value);
		nextAlpha = alpha - fade;
		return true;
	}
};

void P_PrepareVisualSteps();
void P_ClearVisualSteps();

class AActor;
bool P_TryOrderedState(AActor *actor);
void P_PrepareFlight(bool enabled);
void P_ClearFlight();
