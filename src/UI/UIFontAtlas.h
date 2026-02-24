#pragma once

#include "GL/glew.h"

#include <unordered_map>
#include <vector>
#include <string>
#include <ft2build.h>
#include <string>
#include FT_FREETYPE_H

namespace OpenNFS {
    class UIFontAtlas {
      public:
        struct CharacterInfo {
            float ax; // advance.x
            float ay; // advance.y
            float bw; // bitmap.width;
            float bh; // bitmap.height;
            float bl; // bitmap_left;
            float bt; // bitmap_top;
            float tx; // x offset of glyph in texture coordinates
            float ty; // y offset of glyph in texture coordinates
        };
        struct CharacterRange {
            uint32_t start;
            uint32_t end;
        };

        explicit UIFontAtlas() = default;
        ~UIFontAtlas();

        // Delete copy operations (we manage OpenGL resources)
        UIFontAtlas(UIFontAtlas const &) = delete;
        UIFontAtlas &operator=(UIFontAtlas const &) = delete;

        // Move operations
        UIFontAtlas(UIFontAtlas &&other) noexcept;
        UIFontAtlas &operator=(UIFontAtlas &&other) noexcept;

        // Interface
        bool Initialise(FT_Library const &ft, std::string const &fontPath, int size = 48);
        float GetScale() const { return m_scale; }
        GLuint GetTextureID() const;
        uint32_t GetWidth() const;
        uint32_t GetHeight() const;
        GLuint GetVAO() const;
        GLuint GetVBO() const;
        CharacterInfo GetCharacter(uint32_t charIdx) const;

      private:
        bool InitialiseBitmap(std::string const &path, int size);
        void CreateQuad();
        float m_scale{1.0f};
        GLuint m_fontQuadVAO = 0, m_fontQuadVBO = 0;
        GLuint m_fontAtlasTexture = 0;
        unsigned int m_atlasWidth = 0;
        unsigned int m_atlasHeight = 0;
        std::unordered_map<uint32_t, CharacterInfo> m_characters{};
        constexpr static uint32_t MAX_WIDTH = 1024;

        std::vector<struct CharacterRange> const m_characterRanges{
          {32, 127},  // ASCII
          {160, 255},  // Latin-1 suppliments
        };
    };
} // namespace OpenNFS