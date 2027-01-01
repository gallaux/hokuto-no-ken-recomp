#pragma once

#include <memory>

#include "patches/patch.h"

namespace hnk {
enum class Edition { kConsole, kArcade };

// No data from a PS2 disc: the arcade machine as it was. Set before anything starts.
extern bool arcade_only;

// Chosen for this run only (--edition); the saved setting is left alone.
void override_edition(Edition edition);
std::unique_ptr<dream::boot::Patch> make_edition_patch();
std::unique_ptr<dream::boot::Patch> make_kenoh_patch();
std::unique_ptr<dream::boot::Patch> make_warning_patch();
}  // namespace hnk
