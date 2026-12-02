#include <NFS2/CarMaterials.h>
#include <NFS2/NFS2Loader.h>
#include <NFS2/TrackAnimation.h>
#include <iostream>
#include <numeric>
using namespace LibOpenNFS;
static void Require(bool condition, char const *message) {
    if (!condition)
        throw std::runtime_error(message);
}
static void MaterialFixture() {
    Shared::FshTexture texture("test", 2, 3, Shared::PixelFormat::ARGB32);
    for (uint8_t i = 0; i < 6; ++i)
        texture.RawData().insert(texture.RawData().end(), {i, i, i, 255});
    texture.SetStorageRotated(true);
    auto decoded = NFS2::DecodeCarTexture(texture, 7);
    Require(decoded.width == 3 && decoded.height == 2, "Rotated PSH dimensions");
    constexpr unsigned expected[]{4, 2, 0, 5, 3, 1};
    for (unsigned i = 0; i < 6; ++i)
        Require(decoded.data[4 * i] == expected[i], "PSH quarter-turn texel order");
    Shared::FshTexture paint("test", 2, 1, Shared::PixelFormat::ARGB32);
    paint.RawData() = {8, 132, 8, 255, 0, 0, 0, 0};
    auto material = NFS2::DecodeCarTexture(paint, 0);
    Require(material.data[0] == 132 && material.data[1] == 132 && material.data[3] == NFS2::PrimaryPaintAlpha,
            "Quantized green ramp becomes neutral selectable paint");
    Require(material.data[7] == 0, "Transparent pixels stay transparent");
    paint.RawData() = {24, 180, 16, 255, 24, 180, 16, 0};
    material = NFS2::DecodeCarTexture(paint, 0);
    Require(material.data[0] == 180 && material.data[2] == 180 && material.data[3] == NFS2::PrimaryPaintAlpha,
            "Isdera's unequal quantized red/blue paint channels are recoloured");
    Require(material.data[7] == 0, "Quantized paint preserves cut-outs");
    Require(NFS2::PaintSelector(0x018701) == NFS2::PrimaryPaintAlpha && NFS2::PaintSelector(0x870101) == NFS2::SecondaryPaintAlpha &&
                NFS2::PaintSelector(0x878787) == 0,
            "PS1 face materials distinguish primary, secondary and neutral");
}
static void ParserFixture() {
    // Odd table sizes exercise record padding independently. Colours precede normals.
    std::vector<uint8_t> bytes(68 + 4 * 6 + 2 * 4 + 2 * 6 + 32);
    auto put = [&](size_t offset, uint32_t value, unsigned size = 4) {
        for (unsigned i = 0; i < size; ++i)
            bytes[offset + i] = uint8_t(value >> (8 * i));
    };
    put(0, 3);
    put(4, 1);
    put(8, 1);
    put(12, 1);
    put(52, 1);
    put(60, 1);
    put(68, 256, 2);
    put(74 + 2, 256, 2);
    put(80 + 4, 256, 2);
    put(92, 0x123456);
    put(100, 4096, 2);
    put(112, 1);
    put(116, 0, 2);
    put(118, 1, 2);
    put(120, 2, 2);
    put(122, 2, 2);
    auto path = std::filesystem::temp_directory_path() / "onfs-geo-tables.bin";
    {
        std::ofstream file(path, std::ios::binary);
        file.write(reinterpret_cast<char const *>(bytes.data()), bytes.size());
    }
    {
        std::ifstream file(path, std::ios::binary);
        NFS2::GeoBlock<NFS2::PS1> block(file, 0);
        Require(block.colours.size() == 1 && block.colours[0] == 0x123456, "PS1 colour table precedes normals");
        Require(block.normals.size() == 1 && block.normals[0].x == 4096, "PS1 normal table padding");
        Require(block.polygons[0].vertex_idx[2] == 2, "PS1 polygon offset after padded tables");
    }
    std::filesystem::remove(path);
    Require(NFS2::PositionMetres * 65536 == 1 && NFS2::VertexMetres * 256 == 1, "Fixed point geometry is in metres");
    TrackEntity entity(0, EntityType::OBJ_POLY);
    // Animation and static structure origins must use exactly the same conversion.
    entity.animKeyframes.resize(1);
    entity.animKeyframes[0].pt = {65536, 131072, 196608};
    NFS2::DecodeAnimation(entity);
    Require(entity.animation[0].position == glm::vec3(-1, 2, 3), "Animation follows track scale");
}
template <class Platform> unsigned CheckCars(std::filesystem::path const &directory, NFSVersion version) {
    unsigned count = 0;
    for (auto const &entry : std::filesystem::directory_iterator(directory)) {
        if (entry.path().extension() != (version == NFSVersion::NFS_2_SE ? ".qfs" : ".geo"))
            continue;
        auto base = entry.path();
        base.replace_extension();
        if (!NFS2::Loader<Platform>::IsDriveableCar(base.string()))
            continue;
        auto car = NFS2::Loader<Platform>::LoadCar(base.string(), "", version);
        Require(car.metadata.meshes.size() == 5, "Body and four complete wheel assemblies");
        if (base.stem() == "zcorv" || base.stem() == "ff50" || base.stem() == "zff50")
            Require(car.physicsData.torqueCurve.size() == 41, "Original performance table loaded");
        Require(!car.textures.empty() && !car.metadata.colours.empty(), "Textures and paint choices loaded");
        for (auto const &mesh : car.metadata.meshes) {
            Require(!mesh.m_vertices.empty(), "Nonempty vehicle part");
            Require(mesh.m_vertices.size() == mesh.m_uvs.size() && mesh.m_vertices.size() == mesh.m_normals.size(),
                    "Matching vertex attributes");
            for (auto id : mesh.m_texture_indices)
                Require(car.textures.contains(id), "Every polygon resolves a texture layer");
            for (auto const &vertex : mesh.m_vertices)
                Require(std::isfinite(vertex.x) && glm::length(vertex) < 100, "Finite metre-scale vertices");
        }
        auto const &w = car.metadata.meshes[1];
        auto low = w.m_vertices[0], high = low;
        for (auto const &v : w.m_vertices) {
            low = glm::min(low, v);
            high = glm::max(high, v);
        }
        Require(glm::length(low + high) < .001f, "Wheel geometry is centered on its rotation pivot");
        std::cout << base.filename() << " loaded " << car.textures.size() << " materials, " << int(car.physicsData.numberOfGearsAutomatic)
                  << " gears\n";
        ++count;
    }
    Require(count > 0, "Installed vehicle catalog is not empty");
    return count;
}
int main(int argc, char **argv) try {
    ParserFixture();
    MaterialFixture();
    if (argc > 1) {
        std::filesystem::path root = argv[1];
        unsigned count = 0;
        count += CheckCars<NFS2::PC>(root / "NFS_2/gamedata/carmodel/pc", NFSVersion::NFS_2);

        count += CheckCars<NFS2::PC>(root / "NFS_2_SE/gamedata/carmodel/pc", NFSVersion::NFS_2_SE);
        count += CheckCars<NFS2::PC>(root / "NFS_2_PS1", NFSVersion::NFS_2_PS1);
        count += CheckCars<NFS2::PS1>(root / "NFS_3_PS1", NFSVersion::NFS_3_PS1);
        std::cout << count << " installed GEO vehicles validated\n";
    }
} catch (std::exception const &error) {
    std::cerr << error.what() << '\n';
    return 1;
}
