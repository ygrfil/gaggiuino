#include "descale.h"
#include "just_do_coffee.h"
#include "../lcd/lcd.h"

void applyMaintenanceStep(const MaintenanceStep& step, bool descale) {
  temperatureControlForceOff();
  setSteamBoilerRelayOff();
  if (descale) {
    closeValve();
    setSteamValveRelayOn();
    static int lastProgress = -1;
    if (lastProgress != step.progress) {
      lcdSetDescaleCycle(step.progress);
      lastProgress = step.progress;
    }
  } else {
    setSteamValveRelayOff();
    if (step.power) openValve();
    else closeValve();
  }
  setPumpToRawValue(step.power);
}
