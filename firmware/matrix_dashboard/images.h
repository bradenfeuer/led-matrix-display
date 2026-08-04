// ---------- Spotify icon 10x10 ----------
#define _ 0x0000
#define G 0x1EE6
#define Y 0xFEA0
#define S 0xC618   // silver
#define W 0xFFFF   // white (star)
#define C 0x07FF   // cyan drops
#define D 0x4208   // dark gray cloud

const uint16_t spotify14[169] = {
  _,_,_,_,G,G,G,G,G,_,_,_,_,
  _,_,G,G,G,G,G,G,G,G,G,_,_,
  _,G,G,G,G,G,G,G,G,G,G,G,_,
  _,G,G,_,_,_,_,_,G,G,G,G,_,
  G,G,_,_,G,G,G,_,_,_,G,G,G,
  G,G,G,G,G,G,G,G,G,_,_,G,G,
  G,G,G,_,_,_,_,_,_,G,G,G,G,
  G,G,G,_,G,G,G,G,_,_,G,G,G,
  G,G,G,G,G,G,G,G,G,G,G,G,G,
  _,G,G,_,_,_,_,_,_,G,G,G,_,
  _,G,G,G,G,G,G,G,_,G,G,G,_,
  _,_,G,G,G,G,G,G,G,G,G,_,_,
  _,_,_,_,G,G,G,G,G,_,_,_,_

};
#undef G
#define O 0xBAC0   // burnt orange (191,90,0) — tune on panel
const uint16_t longhorn24[350] = {
  O,O,O,O,_,_,_,_,_,_,_,_,_,_,_,_,_,_,_,_,_,O,O,O,O,
  _,_,O,O,O,_,_,_,_,_,_,_,_,_,_,_,_,_,_,_,O,O,O,_,_,
  _,_,_,O,O,O,_,_,_,_,_,_,_,_,_,_,_,_,_,O,O,O,_,_,_,
  _,_,_,_,O,O,O,_,_,O,O,O,O,O,O,O,_,_,O,O,O,_,_,_,_,
  _,_,_,_,_,O,O,O,O,O,O,O,O,O,O,O,O,O,O,O,_,_,_,_,_,
  _,_,_,_,_,_,_,O,O,O,O,O,O,O,O,O,O,O,_,_,_,_,_,_,_,
  _,_,_,_,_,O,O,O,O,O,O,O,O,O,O,O,O,O,O,O,_,_,_,_,_,
  _,_,_,_,_,_,O,O,_,O,O,O,O,O,O,O,_,O,O,_,_,_,_,_,_,
  _,_,_,_,_,_,_,_,_,O,O,O,O,O,O,O,_,_,_,_,_,_,_,_,_,
  _,_,_,_,_,_,_,_,_,_,O,O,O,O,O,_,_,_,_,_,_,_,_,_,_,
  _,_,_,_,_,_,_,_,_,_,O,O,O,O,O,_,_,_,_,_,_,_,_,_,_,
  _,_,_,_,_,_,_,_,_,_,O,O,O,O,O,_,_,_,_,_,_,_,_,_,_,
  _,_,_,_,_,_,_,_,_,_,O,O,O,O,O,_,_,_,_,_,_,_,_,_,_,
  _,_,_,_,_,_,_,_,_,_,_,O,O,O,_,_,_,_,_,_,_,_,_,_,_
};
// ---------- weather icons, 10x10 ----------
const uint16_t sunIcon[100]   = {
  _,_,_,_,Y,_,_,_,_,_,
  _,_,_,_,Y,_,_,_,_,_,
  _,Y,_,Y,Y,Y,_,Y,_,_,
  _,_,Y,_,_,_,Y,_,_,_,
  Y,Y,Y,_,_,_,Y,Y,Y,_,
  _,_,Y,_,_,_,Y,_,_,_,
  _,Y,_,Y,Y,Y,_,Y,_,_,
  _,_,_,_,Y,_,_,_,_,_,
  _,_,_,_,Y,_,_,_,_,_,
  _,_,_,_,_,_,_,_,_,_
};
#undef Y
#define G 0x8410   // gray
const uint16_t moonIcon[100]  = {
  _,_,_,S,S,S,S,_,_,_,
  _,_,S,S,S,_,_,_,_,_,
  _,S,S,S,_,_,_,_,_,_,
  _,S,S,_,_,_,_,_,_,_,
  S,S,S,_,_,_,_,_,_,_,
  S,S,S,_,_,_,_,_,_,_,
  _,S,S,_,_,_,_,_,_,_,
  _,S,S,S,_,_,_,_,_,_,
  _,_,S,S,S,_,_,_,_,_,
  _,_,_,S,S,S,S,_,_,_
 };
const uint16_t cloudIcon[100] = {
  _,_,_,_,_,_,_,_,_,_,
  _,_,_,_,_,_,_,_,_,_,
  _,_,_,W,W,W,_,_,_,_,
  _,_,W,W,W,W,W,W,_,_,
  _,W,W,W,W,W,W,W,W,_,
  W,W,W,W,W,W,W,W,W,W,
  G,G,G,G,G,G,G,G,G,G,
  _,G,G,G,G,G,G,G,G,_,
  _,_,_,_,_,_,_,_,_,_,
  _,_,_,_,_,_,_,_,_,_

};
const uint16_t rainIcon[100]  = {
  _,_,_,W,W,W,_,_,_,_,
  _,_,W,W,W,W,W,W,_,_,
  _,W,W,W,W,W,W,W,W,_,
  _,G,G,G,G,G,G,G,G,_,
  _,_,C,_,_,C,_,_,C,_,
  _,_,_,_,_,_,_,_,_,_,
  _,C,_,_,C,_,_,C,_,_,
  _,_,_,_,_,_,_,_,_,_,
  _,_,_,_,_,_,_,_,_,_,
  _,_,_,_,_,_,_,_,_,_,
};
const uint16_t snowIcon[100]  = {
  _,_,_,W,W,W,_,_,_,_,
  _,_,W,W,W,W,W,W,_,_,
  _,W,W,W,W,W,W,W,W,_,
  _,G,G,G,G,G,G,G,G,_,
  _,_,W,_,_,W,_,_,W,_,
  _,_,_,_,_,_,_,_,_,_,
  _,W,_,_,W,_,_,W,_,_,
  _,_,_,_,_,_,_,_,_,_,
  _,_,_,_,_,_,_,_,_,_,
  _,_,_,_,_,_,_,_,_,_,
};
#define Y 0xFFE0
const uint16_t stormIcon[100] = {
  _,_,_,D,D,D,_,_,_,_,
  _,_,D,D,D,D,D,D,_,_,
  _,D,D,D,D,D,D,D,D,_,
  _,D,D,D,D,D,D,D,D,_,
  _,_,_,_,_,Y,Y,_,_,_,
  _,_,_,_,Y,Y,_,_,_,_,
  _,_,_,Y,Y,Y,Y,_,_,_,
  _,_,_,_,Y,Y,_,_,_,_,
  _,_,_,Y,Y,_,_,_,_,_,
  _,_,_,Y,_,_,_,_,_,_
};

// lookup by weather category (0=clear placeholder, 1=cloudy, 2=rain, 3=snow, 4=storm)
const uint16_t* catIcons[] = {sunIcon, cloudIcon, rainIcon, snowIcon, stormIcon};

#undef _
#undef G
#undef Y
#undef S
#undef W
#undef C
#undef D
#undef O