#pragma once
#include "MenuTheme.h"

#include <memory>
#include "UIFont.h"
#include "UIFontAtlas.h"
#include "UIResource.h"

namespace OpenNFS {
    // Shared by all UI managers on the render thread. The engine retains a lease
    // across state transitions and releases it before destroying the GL context.
    class UIAssets {
      public:
        static std::shared_ptr<UIAssets const> Acquire();
        ~UIAssets();
        UIAssets(UIAssets const &) = delete;
        UIAssets &operator=(UIAssets const &) = delete;

        MenuTheme classicTheme;
        std::map<std::string, UIFont> fonts;
        std::map<std::string, UIFontAtlas> atlases;
        std::map<std::string, UIResource> images;

      private:
        UIAssets() = default;
        void Load();
    };
} // namespace OpenNFS
