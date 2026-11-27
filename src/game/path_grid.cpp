#include "vco/game/navigation.hpp"
#include <cmath>
namespace vco::game {
PathGrid PathGrid::load(const std::filesystem::path &path, MapFrame frame) {
    std::ifstream input(path, std::ios::binary);
    if (!input)
        throw std::runtime_error("Missing PATH");
    // The supplied BBO resources include 4096x4096 grids. Bound both encoded
    // input and decoded cells before allocation; these are resource limits.
    constexpr std::size_t maximum_dimension = 4096;
    constexpr std::size_t maximum_cells = maximum_dimension * maximum_dimension;
    input.seekg(0, std::ios::end);
    const auto encoded_size = input.tellg();
    if (encoded_size < 8 || encoded_size > std::streamoff(8 + 4 * maximum_cells))
        throw std::runtime_error("Invalid PATH size");
    input.seekg(0);
    Bytes bytes(static_cast<std::size_t>(encoded_size));
    if (!input.read(reinterpret_cast<char *>(bytes.data()), bytes.size()))
        throw std::runtime_error("Cannot read PATH");
    if (bytes.size() < 8 || bytes.size() % 4)
        throw std::runtime_error("Truncated PATH");
    protocol::Reader reader(bytes);
    PathGrid result;
    const auto columns = reader.u32(), rows = reader.u32();
    result.frame_ = frame;
    if (columns < 1 || columns > maximum_dimension || rows < 1 || rows > maximum_dimension ||
        !std::isfinite(frame.x) || !std::isfinite(frame.z) || !std::isfinite(frame.width) ||
        !std::isfinite(frame.height) || frame.width <= 0 || frame.height <= 0)
        throw std::runtime_error("Invalid PATH dimensions");
    result.columns = static_cast<int>(columns);
    result.rows = static_cast<int>(rows);
    const std::size_t size = std::size_t(columns) * rows;
    result.cells_.reserve(size);
    while (reader.position < bytes.size()) {
        auto run = static_cast<std::int32_t>(reader.u32());
        auto count = std::abs(std::int64_t(run));
        if (count == 0 || count > static_cast<std::int64_t>(size - result.cells_.size()))
            throw std::runtime_error("Invalid PATH run");
        result.cells_.insert(result.cells_.end(), count, run < 0 ? 1 : 0);
    }
    if (result.cells_.size() != size)
        throw std::runtime_error("Incomplete PATH");
    return result;
}
std::optional<std::pair<int, int>> PathGrid::cell(Point at) const {
    if (!std::isfinite(at.x) || !std::isfinite(at.z))
        return {};
    float x = (at.x - frame_.x) / (frame_.width / columns), z = (at.z - frame_.z) / (frame_.height / rows);
    if (!std::isfinite(x) || !std::isfinite(z) || x <= -1 || z <= -1 || x >= columns || z >= rows)
        return {};
    return std::pair{int(x), rows - 1 - int(z)};
}
Point PathGrid::center(int column, int row) const {
    return {frame_.x + (column + .5f) * (frame_.width / columns),
            frame_.z + (rows - 1 - row + .5f) * (frame_.height / rows)};
}
bool PathGrid::open(int column, int row) const {
    return column >= 0 && column < columns && row >= 0 && row < rows && cells_[row * columns + column] == 0;
}
bool PathGrid::step(int from_column, int from_row, int column, int row) const {
    return std::abs(column - from_column) <= 1 && std::abs(row - from_row) <= 1 && open(column, row) &&
           (column == from_column || row == from_row || (open(from_column, row) && open(column, from_row)));
}
bool PathGrid::line(Point from, Point to) const {
    auto first = cell(from), last = cell(to);
    if (!first || !last)
        return false;
    auto [x0, y0] = *first;
    auto [x1, y1] = *last;
    if (x0 == x1) {
        for (int y = std::min(y0, y1); y <= std::max(y0, y1); ++y)
            if (!open(x0, y))
                return false;
        return true;
    }
    if (y0 == y1) {
        for (int x = std::min(x0, x1); x <= std::max(x0, x1); ++x)
            if (!open(x, y0))
                return false;
        return true;
    }
    if (x1 < x0) {
        std::swap(x0, x1);
        std::swap(y0, y1);
    }
    float slope = float(y1 - y0) / (x1 - x0), half = slope * .5f, at = y0 + .5f;
    int previous = y0;
    for (int x = x0; x <= x1; ++x) {
        at += x == x0 || x == x1 ? half : slope;
        int boundary = std::floor(at);
        for (int row = std::min(previous, boundary); row <= std::max(previous, boundary); ++row)
            if (!open(x, row))
                return false;
        previous = boundary;
    }
    return true;
}
bool SearchArea::contains(Point point) const {
    return point.x > left && point.x < right && point.z > bottom && point.z < top;
}
} // namespace vco::game
