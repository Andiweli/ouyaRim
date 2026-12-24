// What app_interact_records.cpp (the game data) and app_interact_test.cpp (the world and the play) agree on.
#pragma once

#include <osk/types.h>

#include <string>

enum : u32 {
    TAMRIEL_CELL = 0xD74, DUNGEON = 0x6000, SHOP = 0x5000,
    B_PILLAR = 0x9001, B_LEVER, B_GATE, B_URN, B_PLATE, B_DOOR, B_ROCK, B_KEEPER, B_FIRE,
    R_PILLAR = 0x9101, R_LEVER, R_GATE, R_GRILLE, R_URN, R_PLATE, R_ROCK, R_DOOR_OUT, R_DOOR_IN, R_FIRE, R_FIRE_OFF,
    B_BLADE = 0x9011, B_LIFT, B_DIAL, B_TARGET, B_LINK,
    R_BLADE = 0x9111, R_LIFT, R_DIAL, R_TARGET, R_SWITCH_BLADE, R_SWITCH_LIFT, R_SWITCH_DIAL, R_LINK,
    F_WHITERUN = 0x267EA, /* its crime faction: the jail marker is R_ROCK */
    Q_ANY = 0x9201, M_BURN = 0x9202, S_BURN = 0x9203
};
// Where things are (both sides place them the same).
static const f32 PILLAR_POS[3] = {0.f, 150.f, 0.f}, LEVER_POS[3] = {400.f, 150.f, 100.f}, GATE_POS[3] = {400.f, 900.f, 0.f},
                 GRILLE_POS[3] = {0.f, 900.f, 0.f}, URN_POS[3] = {-400.f, 120.f, 0.f}, PLATE_POS[3] = {-400.f, -600.f, 60.f},
                 ROCK_POS[3] = {-800.f, 150.f, 0.f}, FIRE_POS[3] = {900.f, -600.f, 0.f}, FIRE_OFF_POS[3] = {1500.f, -600.f, 0.f};
static const f32 DOOR_OUT_POS[3] = {6290.f, 6144.f, 100.f}, DOOR_IN_POS[3] = {0.f, -200.f, 100.f};
static const f32 GATE_DELAY = 0.5f;
// Machines: a switch each. The blade crosses the place in front of its switch, the lift goes 200 units north and turns.
static const f32 SWITCH_BLADE_POS[3] = {-1200.f, 800.f, 100.f}, BLADE_POS[3] = {-1500.f, 690.f, 0.f}, SWITCH_LIFT_POS[3] = {-1200.f, 1400.f, 100.f},
                 LIFT_POS[3] = {-1700.f, 1300.f, 0.f}, SWITCH_DIAL_POS[3] = {1200.f, 1400.f, 100.f}, DIAL_POS[3] = {1700.f, 1300.f, 0.f},
                 TARGET_POS[3] = {900.f, 900.f, 100.f}, LINK_POS[3] = {-400.f, 80.f, 100.f};
static const f32 BLADE_WAY = 600.f, LIFT_WAY = 200.f, LIFT_SPEED = 200.f;

// records.osk, quest_ai.osk, ui_records.osk and scripts.osk in `dir`, by the converters from a plugin made here.
bool interact_write_records(const std::string &dir);
// doors.osk: the blade's clip ("Swing"), and the pillar's behaviour file.
bool interact_write_doors(const std::string &dir);
