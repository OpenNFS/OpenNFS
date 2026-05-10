#include <Shared/Audio/EaAudioStream.h>
#include <iostream>
#include <span>

namespace {
    using Bytes=std::vector<std::uint8_t>;
    void Require(bool condition, char const *message) { if (!condition) throw std::runtime_error(message); }
    void Word(Bytes &bytes, std::uint32_t value) {
        for (unsigned i=0; i<4; ++i) bytes.push_back(static_cast<std::uint8_t>(value>>(8*i)));
    }
    void Chunk(Bytes &file, char const *tag, Bytes const &payload) {
        file.insert(file.end(),tag,tag+4);
        Word(file,static_cast<std::uint32_t>(payload.size()+8));
        file.insert(file.end(),payload.begin(),payload.end());
    }
    Bytes Fixture(unsigned declaredFrames=2) {
        Bytes file;
        Chunk(file,"SCHl",{'P','T',0,0,0xfd,0x82,1,2,0x83,1,7,0x85,1,static_cast<std::uint8_t>(declaredFrames),0xff});
        Chunk(file,"SCCl",{1,0,0,0});
        Chunk(file,"SCDl",{2,0,0,0,0,0,0,0,0,0,0,0,0,0xcc,0x78,0x98});
        Chunk(file,"SCEl",{});
        return file;
    }
}

int main() {
    auto const path=std::filesystem::temp_directory_path()/"opennfs-ea-audio-test.asf";
    try {
        auto write=[&](Bytes const &bytes) {
            std::ofstream file(path,std::ios::binary);
            file.write(reinterpret_cast<char const *>(bytes.data()),bytes.size());
        };
        write(Fixture());
        {
            LibOpenNFS::Shared::EaAudioStream stream(path);
            Require(stream.Format().sampleRate==22050 && stream.Format().channels==2,"PC defaults and stereo format");
            std::vector<std::int16_t> samples;
            Require(stream.ReadBlock(samples) && samples==std::vector<std::int16_t>{7,-8,-7,-8},"Signed nibbles and partial group decode");
            Require(!stream.ReadBlock(samples) && samples.empty(),"End chunk must finish stream");
            stream.Rewind();
            Require(stream.ReadBlock(samples) && samples.front()==7,"Rewind must reset stream state");
        }
        auto rejects=[&](Bytes const &bytes) {
            write(bytes);
            try {
                LibOpenNFS::Shared::EaAudioStream stream(path);
                std::vector<std::int16_t> samples;
                while (stream.ReadBlock(samples)) {}
                return false;
            } catch (std::runtime_error const &) { return true; }
        };
        Bytes pcm;
        Chunk(pcm,"SCHl",{'P','T',0,0,0xfd,0x82,1,2,0x85,1,2,0xff});
        Chunk(pcm,"SCDl",{2,0,0,0,0,128,255,127,255,255,1,0});
        Chunk(pcm,"SCEl",{});
        auto sections=pcm;
        auto adpcm=Fixture();
        sections.insert(sections.end(),adpcm.begin(),adpcm.end());
        write(sections);
        {
            LibOpenNFS::Shared::EaAudioStream stream(path);
            std::vector<std::int16_t> samples;
            Require(stream.ReadBlock(samples) && samples==std::vector<std::int16_t>{-32768,32767,-1,1},"Signed stereo PCM");
            Require(!stream.ReadBlock(samples) && stream.NextSection(),"Advance to second section");
            Require(stream.ReadBlock(samples) && samples==std::vector<std::int16_t>{7,-8,-7,-8},"Section changes codec");
            Require(!stream.ReadBlock(samples) && !stream.NextSection(),"Last section ends at EOF");
        }
        Require(rejects(Fixture(1)),"Declared sample count must bound decoding");
        auto truncated=Fixture(); truncated.pop_back();
        Require(rejects(truncated),"Truncated end chunk must fail");
        auto oversized=Fixture(); oversized[4]=oversized[5]=oversized[6]=oversized[7]=255;
        Require(rejects(oversized),"Chunk sizes must be bounded before allocating");
        auto missing=Fixture(); missing.resize(19);
        Require(rejects(missing),"Truncated format header must fail");
        std::filesystem::remove(path);
        std::cout << "EA audio tests passed\n";
        return 0;
    } catch (std::exception const &error) {
        std::filesystem::remove(path);
        std::cerr << error.what() << '\n';
        return 1;
    }
}
