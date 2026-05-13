#pragma once
#include <filesystem>
#include <istream>
#include <map>
#include <string>

namespace OpenNFS {
    struct HudRectangle {
        float x{}, y{}, width{}, height{}; // Normalized, origin at top left.
    };
    enum class HudRectangleEncoding { Corners, PositionAndSize };

    class HudLayout {
      public:
        static HudLayout Load(std::filesystem::path const &path, HudRectangleEncoding encoding);
        static HudLayout Read(std::istream &input, HudRectangleEncoding encoding);
        HudRectangle const *Find(std::string const &name) const;
        std::map<std::string, HudRectangle> const &Rectangles() const { return m_rectangles; }
      private:
        std::map<std::string, HudRectangle> m_rectangles;
    };
}
