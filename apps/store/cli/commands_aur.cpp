// The AUR and Omarchy's setups (docs/specs/grassland.md GL43 to GL45).
#include "change.h"

namespace grassfield::land {

int installOther(const Invocation &, const Candidate &) { return exits::Failed; }
int enableAur(const Invocation &) { return exits::Failed; }
int disableAur() { return exits::Failed; }

int upgradeAur(const Invocation &, const QList<Update> &) { return exits::Failed; }

} // namespace grassfield::land
