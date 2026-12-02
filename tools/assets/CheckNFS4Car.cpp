#include <NFS4/PC/NFS4Loader.h>
#include <iostream>

namespace OpenNFS::Tools::Assets {

    int CheckNFS4Car(int argc, char **argv) {
        try {
            if (argc != 3)
                throw std::runtime_error("Usage: AssetTool nfs4-car car-directory extraction-directory");
            auto const car = LibOpenNFS::NFS4::Loader::LoadCar(argv[1], argv[2], NFSVersion::NFS_4);
            LibOpenNFS::NFS4::FceFile source;
            if (!LibOpenNFS::NFS4::FceFile::Load(std::string(argv[2]) + "/car.fce", source))
                throw std::runtime_error("Cannot load reference FCE");
            constexpr glm::vec3 handedness{-1, 1, 1};
            if (car.metadata.paintAlphaCodes != glm::vec4(224, 96, 160, 32) || car.metadata.colours.size() != source.nColours)
                throw std::runtime_error("Missing paint material slots or colour options");
            auto rgb = [](auto colour) { return LibOpenNFS::TextureUtils::HSLToRGB({colour.H, colour.S, colour.B, colour.T}); };
            for (size_t i = 0; i < source.nColours; ++i) {
                auto const &paint = car.metadata.colours[i];
                if (paint.colour != rgb(source.primaryColours[i]) || paint.colourSecondary != rgb(source.secondaryColours[i]) ||
                    paint.colourInterior != rgb(source.interiorColours[i]) || paint.colourDriver != rgb(source.driverHairColours[i]))
                    throw std::runtime_error("Imported palette differs from FCE colours");
            }
            if (car.metadata.nfs4ModelHalfSize != source.modelHalfSize)
                throw std::runtime_error("Collision dimensions changed");
            for (size_t part = 0; part < source.nParts; ++part) {
                auto const &mesh = car.metadata.meshes.at(part);
                if (mesh.position != source.partCoords[part] * handedness)
                    throw std::runtime_error("Scaled part attachment");
                for (size_t vertex = 0; vertex < mesh.m_vertices.size(); ++vertex)
                    if (mesh.m_vertices.at(vertex) != source.carParts[part].vertices.at(mesh.m_vertexIndices.at(vertex)) * handedness)
                        throw std::runtime_error("Scaled FCE geometry");
            }
            for (size_t dummy = 0; dummy < source.nDummies; ++dummy)
                if (car.metadata.dummies.at(dummy).position != source.dummyCoords[dummy] * handedness)
                    throw std::runtime_error("Scaled light attachment");
            std::cout << "FCE dimensions, mesh attachments and lights use original world units\n";
        } catch (std::exception const &error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
        return 0;
    }

} // namespace OpenNFS::Tools::Assets
