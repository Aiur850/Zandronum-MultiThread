#pragma once
// Both functions run on the game thread. Begin joins all coordinate workers
// before any actor tick; End invalidates all prepared paths for this tick.
void P_BeginActorSight();
void P_EndActorSight(bool benchmark);
