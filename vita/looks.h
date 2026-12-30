#pragma once
// What the player chose for the gun in the hand, or the Pack-a-Punch gave it (looks.cpp, by the game's own table): names of materials and of pictures, null: as it is. id: another one for another look.
struct GunLook { unsigned id; const char *gold[6], *black[6], *camo[3][2], *lens[2][2], *dot[2]; /* pairs: this picture gives way to that one */ float colour[4]; }; // colour: of a reflex sight's dot
struct WeaponVariantDef; void vita_gun_look(GunLook &l, const WeaponVariantDef *v, unsigned options); // looks.cpp; options: the renderOptions_s of the weapon in the hand
