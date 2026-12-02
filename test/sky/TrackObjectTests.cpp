#include <NFS2/NFS2Loader.h>
#include <NFS2/TrackObjects.h>
#include <iostream>
#include <set>

using namespace LibOpenNFS;
static void Require(bool condition, char const *message) {
    if (!condition) throw std::runtime_error(message);
}

template<class Platform> void CheckInstalled(std::filesystem::path const &directory, NFSVersion version) {
    unsigned totalSolid{}, totalDynamic{};
    for (auto const &file : std::filesystem::directory_iterator(directory)) {
        if (file.path().extension() != ".trk") continue;
        NFS2::TrkFile<Platform> raw;
        Require(NFS2::TrkFile<Platform>::Load(file.path().string(), raw, version), "Installed TRK loads");
        unsigned expectedSolid{}, expectedDynamic{};
        for (auto const &super : raw.superBlocks) for (auto block : super.trackBlocks) {
            if (!block.IsBlockPresent(NFS2::TRACK_OBJECT_BLOCK_ID)) continue;
            auto const objects = block.GetExtraObjectBlock(NFS2::TRACK_OBJECT_BLOCK_ID).trackObjects;
            auto const structures = block.GetExtraObjectBlock(NFS2::STRUCTURE_BLOCK_ID).structures;
            for (auto id : {NFS2::STRUCTURE_REF_BLOCK_A_ID, NFS2::STRUCTURE_REF_BLOCK_B_ID, NFS2::STRUCTURE_REF_BLOCK_C_ID}) {
                if (!block.IsBlockPresent(id)) continue;
                for (auto const &placement : block.GetExtraObjectBlock(id).structureReferences) {
                    if (!placement.trackObjectIndex) continue;
                    Require(*placement.trackObjectIndex < objects.size(), "Object reference stays within its own block");
                    Require(placement.structureRef < structures.size(), "Object mesh exists");
                    if (structures[placement.structureRef].nVerts < 3 || !structures[placement.structureRef].nPoly) continue;
                    if (objects[*placement.trackObjectIndex].type == 2) ++expectedDynamic;
                    else ++expectedSolid;
                }
            }
        }
        auto path = file.path(); path.replace_extension();
        auto const track = NFS2::Loader<Platform>::LoadTrack(version, path.string());
        unsigned solid{}, dynamic{};
        std::set<uint32_t> ids;
        for (auto const &block : track.trackBlocks) for (auto const &object : block.objects) {
            Require(ids.insert(object.entityID).second, "Every prop placement has a distinct identity");
            if (object.collidable) { if (object.dynamic) ++dynamic; else ++solid; }
        }
        Require(solid == expectedSolid && dynamic == expectedDynamic, "Every linked solid and knockable prop is emitted exactly once");
        totalSolid += solid; totalDynamic += dynamic;
    }
    Require(totalSolid && totalDynamic, "Installed catalog contains solid and knockable props");
    std::cout << int(version) << ": " << totalSolid << " solid, " << totalDynamic << " knockable\n";
}

int main(int argc, char **argv) try {
    // Record parsing, including the formerly discarded fourth type-4 word.
    std::vector<uint8_t> bytes(48);
    auto put = [&](size_t offset, uint32_t value, unsigned size) {
        for (unsigned i = 0; i < size; ++i) bytes[offset+i] = uint8_t(value >> (8*i));
    };
    put(0,28,4); put(4,11,2); put(6,1,2); put(8,65536,4);
    put(20,256,2); put(22,42,2); bytes[24]=6; bytes[27]=2;
    put(28,20,2); bytes[30]=4; bytes[31]=7; put(32,65536,4); put(44,0,4);
    auto const path = std::filesystem::temp_directory_path()/"onfs-track-object-fixture.bin";
    { std::ofstream output(path,std::ios::binary); output.write(reinterpret_cast<char const *>(bytes.data()),bytes.size()); }
    {
        std::ifstream input(path,std::ios::binary);
        NFS2::ExtraObjectBlock<NFS2::PC> block(input,NFSVersion::NFS_2);
        NFS2::StructureRefBlock placement(input);
        Require(block.trackObjects.size()==1 && block.trackObjects[0].objectId==42 && block.trackObjects[0].radius==256,
                "XBID 11 fields decoded");
        Require(placement.trackObjectIndex==0 && placement.structureRef==7 && placement.refCoordinates.x==65536,
                "Type-4 placement retains its collision reference");
        TrackEntity entity(0,EntityType::OBJ_POLY);
        Require(NFS2::ApplyTrackObjectCollision(entity,placement,block.trackObjects) && entity.collidable && entity.dynamic,
                "Type 2 is knockable");
        block.trackObjects[0].type=1;
        Require(NFS2::ApplyTrackObjectCollision(entity,placement,block.trackObjects) && entity.collidable && !entity.dynamic,
                "Type 1 remains solid");
        block.trackObjects[0].type=3;
        Require(NFS2::ApplyTrackObjectCollision(entity,placement,block.trackObjects) && !entity.dynamic,
                "Unresolved PS1 type 3 stays solid");
        placement.trackObjectIndex=1;
        Require(!NFS2::ApplyTrackObjectCollision(entity,placement,block.trackObjects), "Invalid links are rejected");
    }
    std::filesystem::remove(path);
    if (argc==2) {
        std::filesystem::path root=argv[1];
        CheckInstalled<NFS2::PC>(root/"NFS_2/gamedata/tracks/pc",NFSVersion::NFS_2);
        CheckInstalled<NFS2::PC>(root/"NFS_2_SE/gamedata/tracks/se",NFSVersion::NFS_2_SE);
        CheckInstalled<NFS2::PC>(root/"NFS_2_PS1",NFSVersion::NFS_2_PS1);
        CheckInstalled<NFS2::PS1>(root/"NFS_3_PS1",NFSVersion::NFS_3_PS1);
    }
} catch(std::exception const &error) { std::cerr << error.what() << '\n'; return 1; }
