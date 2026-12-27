// PALMO - icosfera condivisa tra simulazione e disegno.
#include <map>

#include "render.h"

IcoMesh makeIco(int sub) {
  IcoMesh m;
  const float t = (1 + std::sqrt(5.f)) / 2;
  const V3 v[12] = {{-1, t, 0}, {1, t, 0}, {-1, -t, 0}, {1, -t, 0}, {0, -1, t}, {0, 1, t}, {0, -1, -t}, {0, 1, -t}, {t, 0, -1}, {t, 0, 1}, {-t, 0, -1}, {-t, 0, 1}};
  const uint32_t f[60] = {0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8,
                          3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9, 4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1};
  for (V3 p : v) m.v.push_back(norm(p));
  m.idx.assign(f, f + 60);
  for (int s = 0; s < sub; s++) {
    std::map<uint64_t, uint32_t> mid;
    std::vector<uint32_t> out;
    auto M = [&](uint32_t a, uint32_t b) {
      uint64_t k = a < b ? ((uint64_t)a << 32) | b : ((uint64_t)b << 32) | a;
      auto it = mid.find(k);
      if (it != mid.end()) return it->second;
      uint32_t i = (uint32_t)m.v.size();
      m.v.push_back(norm(m.v[a] + m.v[b]));
      mid[k] = i;
      return i;
    };
    for (size_t i = 0; i < m.idx.size(); i += 3) {
      uint32_t a = m.idx[i], b = m.idx[i + 1], c = m.idx[i + 2], x = M(a, b), y = M(b, c), z = M(c, a);
      for (uint32_t q : {a, x, z, b, y, x, c, z, y, x, y, z}) out.push_back(q);
    }
    m.idx.swap(out);
  }
  return m;
}
