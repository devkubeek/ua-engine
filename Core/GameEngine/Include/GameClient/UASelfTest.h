// UA build: the game tests itself without a window (UASelfTest.cpp). Only with the variable UA_SELFTEST.
#pragma once

#include "Lib/BaseType.h"

Bool UASelfTest_on();
void UASelfTest_update();			///< once per drawn frame
extern Int UASelfTest_shot;		///< above 0: the display saves the frame it is drawing as test<number>.png
