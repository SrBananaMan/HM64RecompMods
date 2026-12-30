#include "common.h"
#include "modding.h"

#include "system/flags.h"

#include "game/gameStatus.h"

/*
 * DEFAULT_MORNING still runs all normal start-of-day setup and cutscene checks.
 * Clearing only EAT_BREAKFAST makes loadLevel choose regular player control
 * instead of the breakfast eating action.
 */
RECOMP_HOOK("loadLevel")
void skipBreakfast(void) {
    clearDailyEventBit(EAT_BREAKFAST);
}
