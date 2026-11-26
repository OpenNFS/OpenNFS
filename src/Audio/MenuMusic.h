#pragma once
#include "StreamingMusic.h"

namespace OpenNFS {
    struct MenuSong {
        std::string id, title;
        std::filesystem::path path;
        bool eligible{true};
    };

    // Lives across menu states. Playback takes a snapshot so the decoding
    // worker never reads mutable UI settings.
    class MenuMusic {
      public:
        MenuMusic(std::filesystem::path const &resources, std::vector<std::string> &excludedSongs);
        void Update(bool inMenu, bool muted, float volume);
        void SetEligible(std::size_t song, bool eligible);
        std::vector<MenuSong> const &Songs() const { return m_songs; }
        std::string const &Error() const { return m_error; }
      private:
        std::vector<MenuSong> m_songs;
        std::vector<std::string> &m_excludedSongs;
        std::unique_ptr<StreamingMusic> m_player;
        std::string m_error;
        bool m_failed{};
    };
}
