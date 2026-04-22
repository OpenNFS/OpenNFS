#include "../../src/Audio/PcmQueue.h"
#include <iostream>
#include <thread>
#include <vector>

int main() {
    OpenNFS::PcmQueue queue;
    constexpr std::size_t frames=1000000;
    auto sample=[](std::size_t index) { return static_cast<std::int16_t>(int(index%65536)-32768); };
    std::thread producer([&] {
        std::vector<std::int16_t> block(782);
        for (std::size_t sent=0; sent<frames;) {
            auto const count=std::min(block.size()/2,frames-sent);
            for (std::size_t i=0; i<count; ++i) {
                block[i*2]=sample(sent+i);
                block[i*2+1]=sample(sent+i+17);
            }
            auto const written=queue.Write(std::span(block).first(count*2));
            sent+=written;
            if (!written) std::this_thread::yield();
        }
    });
    std::vector<float> output(1030);
    bool matches=true;
    for (std::size_t received=0; received<frames;) {
        auto const count=queue.Read(output,0.5f);
        for (std::size_t i=0; i<count; ++i)
            if (output[i*2]!=sample(received+i)/65536.f || output[i*2+1]!=sample(received+i+17)/65536.f) matches=false;
        for (std::size_t i=count*2; i<output.size(); ++i) if (output[i]!=0) matches=false;
        received+=count;
        if (!count) std::this_thread::yield();
    }
    producer.join();
    if (queue.Read(output,1)!=0) matches=false;
    if (!matches) { std::cerr << "PCM queue lost/reordered frames or failed to silence underruns\n"; return 1; }
    std::cout << "One million concurrent stereo frames preserved across ring wraps\n";
}
