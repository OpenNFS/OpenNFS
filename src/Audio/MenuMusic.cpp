#include "MenuMusic.h"
#include <fstream>
#include <set>

namespace OpenNFS {
    MenuMusic::MenuMusic(std::filesystem::path const &resources, std::filesystem::path settings)
        : m_settings(std::move(settings)) {
        std::set<std::string> excluded;
        std::ifstream input(m_settings);
        for (std::string line; std::getline(input,line);) excluded.insert(line);
        auto add=[&](std::string id, std::string title, std::filesystem::path path) {
            if (std::filesystem::is_regular_file(path))
                m_songs.push_back({id,std::move(title),std::move(path),!excluded.contains(id)});
        };
        for (int i=1;i<=8;++i) {
            auto const name="show"+std::to_string(i);
            add("NFS_3/"+name,"NFS3 - Showroom "+std::to_string(i),resources/"NFS_3/gamedata/audio/pc"/(name+".mus"));
        }
        for (int i=1;i<=4;++i) {
            auto const name="menu"+std::to_string(i);
            add("NFS_4/"+name,"NFS4 - Menu "+std::to_string(i),resources/"NFS_4/data/audio/music"/(name+".asf"));
        }
    }

    void MenuMusic::SetEligible(std::size_t song, bool eligible) {
        if (song>=m_songs.size() || m_songs[song].eligible==eligible) return;
        m_songs[song].eligible=eligible;
        m_player.reset();
        m_failed=false;
        m_error.clear();
        std::ofstream output(m_settings);
        for (auto const &entry:m_songs) if (!entry.eligible) output<<entry.id<<'\n';
        if (!output) m_error="Could not save menu music settings";
    }

    void MenuMusic::Update(bool inMenu, bool muted, float volume) {
        if (!inMenu || muted) { m_player.reset(); return; }
        if (m_player) {
            m_player->SetVolume(volume);
            auto const error=m_player->Error();
            if (!error.empty()) { m_error=error; m_failed=true; m_player.reset(); }
            return;
        }
        if (m_failed) return;
        std::vector<std::filesystem::path> playlist;
        for (auto const &song:m_songs) if (song.eligible) playlist.push_back(song.path);
        if (playlist.empty()) return;
        try { m_player=std::make_unique<StreamingMusic>(std::move(playlist),volume); }
        catch (std::exception const &error) { m_error=error.what(); m_failed=true; }
    }
}
