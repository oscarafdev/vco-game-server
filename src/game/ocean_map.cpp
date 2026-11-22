#include "vco/game/player.hpp"
#include <cmath>
#include <sstream>
namespace vco::game {
void Player::visit_ocean() {
    auto &info = data.scene(scene);
    if (!sea || !info.ocean || !info.frame)
        return;
    auto f = *info.frame;
    auto at = motion.now();
    double column = (1.0 - (double(at.x) - f.x) / f.width) * 64, row = (double(at.z) - f.z) / f.height * 64;
    if (f.index < 0 || f.index >= 2 || !std::isfinite(column) || !std::isfinite(row) || column < 0 ||
        column >= 64 || row < 0 || row >= 64)
        return;
    int table_row = f.index * 64 + int(row), table_column = int(column) / 32,
        index = table_row * 2 + table_column;
    auto bit = std::uint32_t{1} << (int(column) & 31);
    auto &c = character();
    if (!c.contains("VisitedOcean") || c["VisitedOcean"].is_null())
        c["VisitedOcean"] = Json::array();
    auto &words = c["VisitedOcean"];
    while (words.size() < 256)
        words.push_back(0u);
    auto old = words[index].get<std::uint32_t>();
    if ((old | bit) == old)
        return;
    words[index] = old | bit;
    send(data.packets.table_cell("VisitedOcean", table_row, table_column, words[index]));
    checkpoint();
}
} // namespace vco::game
