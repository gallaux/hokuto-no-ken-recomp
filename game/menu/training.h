#pragma once

#include "game/menu/engine.h"

namespace hnk {

void show_hitboxes(const dream::sh4::Ctx& c, dream::Memory& m);  // when DISPLAY asks for them
void training_frame(const engine::Ctx& c, engine::Memory& m);
void begin_training();                                         // a new match
void apply_training(const engine::Ctx& c, engine::Memory& m);  // the settings changed
void reset_training(const engine::Ctx& c, engine::Memory& m);  // both fighters back to their marks
void release_pads(const engine::Ctx& c, engine::Memory& m);  // both controllers read their own pad
bool recorder_listens();                                     // Select belongs to the input recorder

}  // namespace hnk
