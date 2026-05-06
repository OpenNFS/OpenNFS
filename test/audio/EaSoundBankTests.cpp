#include <Shared/Audio/EaSoundBank.h>
#include <iostream>
#include <fstream>

namespace {
    using Bytes=std::vector<std::uint8_t>;
    void Require(bool condition,char const *message) { if (!condition) throw std::runtime_error(message); }
    void Put(Bytes &bytes,std::size_t position,std::uint32_t value) {
        for (unsigned i=0; i<4; ++i) bytes[position+i]=static_cast<std::uint8_t>(value>>(8*i));
    }
    Bytes Fixture(unsigned version,unsigned channels=2,unsigned codec=0) {
        std::size_t const table=version==2 ? 12 : 20;
        Bytes bytes(table+8);
        bytes[0]='B'; bytes[1]='N'; bytes[2]='K'; bytes[3]='l'; bytes[4]=static_cast<std::uint8_t>(version); bytes[6]=2;
        Put(bytes,table+4,4); // Slot zero absent; slot one immediately after table.
        Bytes header={'P','T',0,0,0xfd,0x82,1,static_cast<std::uint8_t>(channels),0x85,1,2,0x86,1,0,0x87,1,1,
                      0x88,4,0,0,0,0,0x83,1,static_cast<std::uint8_t>(codec),0xff};
        auto const data=bytes.size()+header.size();
        for (unsigned i=0; i<4; ++i) header[19+i]=static_cast<std::uint8_t>(data>>((3-i)*8));
        bytes.insert(bytes.end(),header.begin(),header.end());
        if (codec==7) {
            Bytes encoded(channels*15);
            if (channels==1) { encoded[0]=0x0c; encoded[1]=0x78; }
            else { encoded[0]=0; encoded[1]=0xcc; encoded[2]=0x78; encoded[3]=0x98; }
            bytes.insert(bytes.end(),encoded.begin(),encoded.end());
        } else bytes.insert(bytes.end(),{0,128,255,127,255,255,0,0});
        return bytes;
    }
}

int main() {
    auto const path=std::filesystem::temp_directory_path()/"opennfs-bank-test.bnk";
    try {
        auto const variants=LibOpenNFS::Shared::ParseEaAudioHeaders(
            Bytes{'P','T',0,0,0xfd,0x84,2,0x3e,0x80,0x85,1,2,0xfe,0xfd,0x85,1,3,0x83,1,7,0xff});
        Require(variants.size()==2 && variants[0].format.sampleRate==16000 && variants[1].format.sampleRate==22050 &&
                variants[0].format.sampleFrames==2 && variants[1].format.sampleFrames==3 && variants[1].codec==7,
                "Variant headers must remain separate and reset omitted properties");
        auto const loop=LibOpenNFS::Shared::ParseEaAudioHeader(Bytes{'P','T',0,0,0xfd,0x85,1,2,0x87,1,2,0xff});
        auto const controls=LibOpenNFS::Shared::ParseEaAudioHeader(Bytes{
            'P','T',0,0,0x10,1,0xe1,0x11,2,0x80,0,0x12,3,0xff,0xff,0xfe,0x13,4,0xff,0xff,0xff,0xfd,
            0x17,0xff,0,0,0,5,1,2,3,4,5,0xfd,0x85,1,2,0xff});
        Require(controls.SignedProperty(0x10)==-31 && controls.properties.at(0x10)==225 &&
                controls.SignedProperty(0x11)==-32768 && controls.SignedProperty(0x12)==-2 &&
                controls.SignedProperty(0x13)==-3 && controls.SignedProperty(0x20,60)==60,
                "Signed controls must retain encoded width without changing unsigned metadata");
        Require(controls.encodedProperties.at(0x17)==Bytes({1,2,3,4,5}),"Extended binary field was lost");
        auto const repeated=LibOpenNFS::Shared::ParseEaAudioHeaders(Bytes{
            'P','T',0,0,0x24,1,0x7f,0x24,1,0xff,0xfd,0x85,1,2,0xfe,0x24,0,0xfd,0x85,1,2,0xff});
        Require(repeated[0].controlProperties.size()==2 && repeated[0].controlProperties[0].code==0x24 &&
                repeated[0].controlProperties[0].value==127 && repeated[0].controlProperties[1].value==-1 &&
                repeated[0].SignedProperty(0x24)==-1 && repeated[1].controlProperties.size()==1 &&
                repeated[1].controlProperties[0].value==0,"Repeated controls or variant-local encoded order was lost");
        bool malformedLengthRejected=false;
        try { (void)LibOpenNFS::Shared::ParseEaAudioHeader(Bytes{'P','T',0,0,0x17,0xff,0,0}); }
        catch (std::runtime_error const &) { malformedLengthRejected=true; }
        Require(malformedLengthRejected,"Truncated extended length was accepted");
        Require(loop.loopEnd==2 && loop.properties.at(0x87)==2,"Shipped loop overshoot must be bounded without losing raw metadata");
        auto write=[&](Bytes const &bytes) {
            std::ofstream file(path,std::ios::binary);
            file.write(reinterpret_cast<char const *>(bytes.data()),bytes.size());
        };
        {
            auto controlled=Fixture(4);
            controlled.insert(controlled.begin()+32,{0x17,4,0,0,0,0});
            auto big=[&](std::size_t position,std::uint32_t value) {
                for (unsigned i=0; i<4; ++i) controlled[position+i]=static_cast<std::uint8_t>(value>>((3-i)*8));
            };
            big(28+19+6,static_cast<std::uint32_t>(controlled.size()-8));
            big(34,static_cast<std::uint32_t>(controlled.size()-34));
            controlled.insert(controlled.end(),{64,127,0});
            write(controlled);
            LibOpenNFS::Shared::EaSoundBank bank(path);
            Require(bank.ControlData(1,0x17,3)==Bytes({64,127,0}),"Control pointer must be relative to encoded value bytes");
            Require(bank.ControlData(1,0x15,128).empty(),"Absent control table must preserve playback defaults");
            bool rejected=false;
            try { (void)bank.ControlData(1,0x17,4); } catch (std::runtime_error const &) { rejected=true; }
            Require(rejected,"Control curve must not overrun bank");
            big(34,static_cast<std::uint32_t>(-34));
            write(controlled);
            LibOpenNFS::Shared::EaSoundBank backward(path);
            Require(backward.ControlData(1,0x17,4)==Bytes({'B','N','K','l'}),"Signed backward control pointer changed");
            big(34,0x80000000);
            write(controlled);
            LibOpenNFS::Shared::EaSoundBank invalid(path);
            rejected=false;
            try { (void)invalid.ControlData(1,0x17,1); } catch (std::runtime_error const &) { rejected=true; }
            Require(rejected,"Negative control pointer escaped bank");
        }
        for (auto const version : {2u,4u,5u}) {
            write(Fixture(version));
            LibOpenNFS::Shared::EaSoundBank bank(path);
            Require(bank.Sounds().size()==2 && bank.Sounds()[0].empty() && !bank.Sounds()[1].empty(),"Sparse slots must retain original IDs");
            Require(bank.Decode(1)==std::vector<std::int16_t>{-32768,32767,-1,0},"Interleaved signed PCM must retain stereo order");
            Require(bank.Sounds()[1][0].loopStart==0 && bank.Sounds()[1][0].loopEnd==2,"Inclusive stored loop end must become exclusive");
            bool rejected=false;
            try { (void)bank.Decode(0); } catch (std::runtime_error const &) { rejected=true; }
            Require(rejected,"Absent sample must not alias another slot");
        }
        for (auto const channels : {1u,2u}) {
            write(Fixture(4,channels,7));
            LibOpenNFS::Shared::EaSoundBank bank(path);
            auto const expected=channels==1 ? std::vector<std::int16_t>{7,-8} : std::vector<std::int16_t>{7,-8,-7,-8};
            Require(bank.Decode(1)==expected,"Bank ADPCM nibble packing must preserve mono/stereo order and exact sample count");
        }
        auto rejects=[&](Bytes const &bytes) {
            write(bytes);
            try { LibOpenNFS::Shared::EaSoundBank bank(path); (void)bank.Decode(1); return false; }
            catch (std::runtime_error const &) { return true; }
        };
        auto truncated=Fixture(4); truncated.pop_back();
        Require(rejects(truncated),"PCM range must be checked before decoding");
        auto truncatedAdpcm=Fixture(4,1,7); truncatedAdpcm.pop_back();
        Require(rejects(truncatedAdpcm),"ADPCM groups must be bounded before decoding");
        auto offset=Fixture(4); Put(offset,24,0xffffffff);
        Require(rejects(offset),"Out-of-range relative pointers must fail");
        std::filesystem::remove(path);
        std::cout << "EA sound bank tests passed\n";
        return 0;
    } catch (std::exception const &error) {
        std::filesystem::remove(path);
        std::cerr << error.what() << '\n'; return 1;
    }
}
