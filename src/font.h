// PALMO - il "font delle costellazioni": ogni lettera e' fatta di stelle unite da linee.
// Ogni glifo e' una lista di polilinee separate da spazio; ogni punto sono due cifre "xy"
// su una griglia 4x6 (y verso l'alto). Un punto singolo e' una stella isolata.
#pragma once

// Lettere accentate usate nei testi (codici a un byte, vedi glyph()).
#define E_GRAVE "\x01"
#define A_GRAVE "\x02"
#define U_GRAVE "\x03"
#define O_GRAVE "\x04"

inline const char* glyph(unsigned char c) {
  if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 32);
  switch (c) {
    case 'A': return "0004264440 0242";
    case 'B': return "00063645443303 3342413000";
    case 'C': return "4536160501103041";
    case 'D': return "00062644422000";
    case 'E': return "46060040 0333";
    case 'F': return "460600 0333";
    case 'G': return "45361605011030414323";
    case 'H': return "0006 4046 0343";
    case 'I': return "0006";
    case 'J': return "4641301001";
    case 'K': return "0006 4602 1340";
    case 'L': return "060040";
    case 'M': return "0006234640";
    case 'N': return "00064046";
    case 'O': return "103041453616050110";
    case 'P': return "00063645443303";
    case 'Q': return "103041453616050110 2240";
    case 'R': return "00063645443303 2340";
    case 'S': return "453616050413334241301001";
    case 'T': return "0646 2620";
    case 'U': return "060110304146";
    case 'V': return "062046";
    case 'W': return "0610233046";
    case 'X': return "0640 0046";
    case 'Y': return "062346 2320";
    case 'Z': return "06460040";
    case '0': return "103041453616050110 1135";
    case '1': return "041620";
    case '2': return "05163645440040";
    case '3': return "0516364544334241301001 1333";
    case '4': return "30360242";
    case '5': return "4606033342413000";
    case '6': return "36160501103041423303";
    case '7': return "064620";
    case '8': return "103041423313020110 1304051636454433";
    case '9': return "10304145361605041343";
    case '!': return "0602 00";
    case '.': return "00";
    case ',': return "1100";
    case ':': return "01 04";
    case '\'': return "0604";
    case '-': return "0333";
    case '+': return "0343 2125";
    case '?': return "05163645442322 20";
    case 1: return "46060040 0333 1827";
    case 2: return "0004264440 0242 1928";
    case 3: return "060110304146 1827";
    case 4: return "103041453616050110 1827";
    default: return "";
  }
}

inline float glyphWidth(unsigned char c) {
  if (c == ' ') return 2.2f;
  const char* g = glyph(c);
  int mx = 0;
  for (const char* p = g; *p;) {
    if (*p == ' ') { p++; continue; }
    if (p[0] - '0' > mx) mx = p[0] - '0';
    p += 2;
  }
  return (float)mx;
}
