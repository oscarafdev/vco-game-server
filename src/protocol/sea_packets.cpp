#include "vco/protocol/packets.hpp"
#include <cmath>
#include <iomanip>
#include <sstream>
namespace vco::protocol {
Bytes broadside(int ship, int target, int side, int shell, int balls, float x, float z, float scatter,
                float speed, int seed) {
    float centre = std::max(1.f, std::trunc(scatter)) / 4;
    std::ostringstream line;
    line.imbue(std::locale::classic());
    line << std::fixed << std::setprecision(2) << "3Dfd " << side << ' ' << shell << ' ' << balls << ' '
         << x + centre << " 0.00 " << z + centre << ' ' << std::max(1.f, scatter) << ' '
         << std::max(1.f, speed) << ' ' << seed;
    return script(line.str(), ship, target);
}
Bytes volley(int victim, int shell, int balls, float fraction, float x, float z, const std::string &text,
             std::uint32_t color) {
    std::ostringstream line;
    line.imbue(std::locale::classic());
    line << "3DA\n";
    if (!text.empty())
        line << "info " << text << "\ncolo " << std::hex << std::setw(6) << std::setfill('0')
             << (color & 0xffffff) << std::dec << '\n';
    line << "weff cannon\ntype " << std::clamp(shell, 1, 7) << "\nammonum " << balls << "\nchance "
         << std::fixed << std::setprecision(3) << std::clamp(fraction, 0.f, 1.f) << "\nx "
         << std::setprecision(2) << x << "\ny 0.00\nz " << z << '\n';
    return script(line.str(), victim);
}
} // namespace vco::protocol
