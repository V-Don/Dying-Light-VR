// BF1: the calibration's body part, kept in dlvr\bodyfit.txt (the rules: bodyfit_logic.h). calibscreen.cpp measures and stores, vest.cpp places the
// holsters by it once, in the next level, and writes the torso back. COST: nothing per frame but one interlocked read (BodyFitWaiting).
#pragma once
#include "bodyfit_logic.h"

namespace dlvr {

void BodyFitStore(const bodyfit::Rest& fromHead);          // render thread: measured now; the holsters are to be placed by it
bool BodyFitWaiting(bodyfit::Rest* fromHead);              // game thread: measured and not placed yet
void BodyFitPlaced(const bodyfit::Torso& t, float pouchY); // game thread: done; the torso is kept for the limits
bodyfit::Torso BodyFitTorso(float* pouchY);                // loads the file at the first call; .on = false without one
bool BodyFitSaveWanted();                                  // render thread: the holsters were moved by it, the settings are to be saved (once)

}  // namespace dlvr
