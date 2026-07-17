#include "../src/Renderer/TrackSkyRenderer.h"
#include <GLFW/glfw3.h>
#include <g3log/logworker.hpp>
#include <iostream>

int main() {
    GLFWwindow *window=nullptr;
    try {
        auto worker=g3::LogWorker::createLogWorker(); g3::initializeLogging(worker.get());
        if (!glfwInit()) throw std::runtime_error("GLFW failed");
        glfwWindowHint(GLFW_VISIBLE,GLFW_FALSE);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,3); glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,3);
        glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);
        window=glfwCreateWindow(64,64,"Sky fog verification",nullptr,nullptr);
        if (!window) throw std::runtime_error("Hidden context failed");
        glfwMakeContextCurrent(window); glewExperimental=GL_TRUE;
        if (glewInit()!=GLEW_OK) throw std::runtime_error("GLEW failed");
        while (glGetError()) {}
        auto const projection=glm::perspective(glm::radians(70.f),1.f,.1f,10000.f);
        OpenNFS::FogParameters fog; fog.enabled=true; fog.colour={0,0,1}; fog.table.fill(1);
        LibOpenNFS::Shared::TrackSky sky;
        sky.horizon.skyTop=sky.horizon.skyBottom=sky.horizon.oppositeSkyBottom={255,0,0};
        sky.horizon.earthTop=sky.horizon.earthBottom={255,0,0};
        sky.horizon.hasImage=false; sky.cloudSettings.type=0;
        auto render=[&](auto const &settings,glm::vec3 direction,bool enabled=true) {
            OpenNFS::TrackSkyRenderer renderer(settings);
            glViewport(0,0,64,64); glClearColor(0,0,0,1); glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
            auto const view=glm::lookAt(glm::vec3(0),direction,glm::vec3(0,1,0));
            renderer.Render(projection,view,{},0,enabled ? fog : OpenNFS::FogParameters{});
            std::array<unsigned char,4> pixel;
            glReadPixels(32,32,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel.data());
            if (glGetError()) throw std::runtime_error("Sky fog GL error");
            return pixel;
        };
        auto expect=[&](auto pixel,std::array<int,3> colour,char const *label) {
            for (unsigned i=0;i<3;++i) if (std::abs(int(pixel[i])-colour[i])>2)
                throw std::runtime_error(std::string(label)+": unexpected channel "+std::to_string(i)+" = "+std::to_string(pixel[i]));
        };
        expect(render(sky,{0,1,-1}),{255,0,0},"Upper gradient must bypass fog");
        expect(render(sky,{0,-1,-1}),{0,0,255},"Lower gradient must receive fog");
        expect(render(sky,{0,-1,-1},false),{255,0,0},"Disabled sky fog");
        sky.panorama={1,1,{255,255,255,255}}; sky.horizon.hasImage=true;
        expect(render(sky,{0,0,-1}),{0,0,255},"Panorama must receive fog");
        expect(render(sky,{0,0,-1},false),{255,255,255},"Unfogged panorama");
        sky.horizon.hasImage=false; sky.panorama={};
        sky.clouds={1,1,{255,255,255,255}};
        sky.cloudSettings.type=2; sky.cloudSettings.brightness=255; sky.cloudSettings.variance=0;
        sky.cloudSettings.nimbus=0; sky.cloudSettings.offset=0; sky.cloudSettings.height=750;
        sky.cloudSettings.format=LibOpenNFS::Shared::CloudFormat::NFS3;
        sky.cloudSettings.fog=true;
        expect(render(sky,{0,1,-1}),{0,0,255},"Cloud fog enabled");
        fog.clouds=false;
        expect(render(sky,{0,1,-1}),{255,255,255},"Cloud fog excluded by render mode");
        expect(render(sky,{0,-1,-1}),{0,0,255},"Cloud exclusion retains horizon fog");
        fog.clouds=true;
        sky.cloudSettings.fog=false;
        expect(render(sky,{0,1,-1}),{255,255,255},"Cloud fog disabled by asset");
        sky.cloudSettings.type=0; sky.sun={1,1,{255,255,255,255}};
        sky.sunSettings.enabled=true; sky.sunSettings.rotates=false;
        sky.sunSettings.additive=false; sky.sunSettings.inFront=true;
        sky.sunSettings.theta=0; sky.sunSettings.rho=.25f; sky.sunSettings.radius=500;
        expect(render(sky,{-1,0,0}),{255,255,255},"Sun must bypass fog");
        glfwDestroyWindow(window); glfwTerminate();
        std::cout<<"Sky fog gradient, panorama, cloud flag and sun exemption checks passed\n";
        return 0;
    } catch (std::exception const &error) {
        if (window) glfwDestroyWindow(window);
        glfwTerminate(); std::cerr<<error.what()<<'\n'; return 1;
    }
}
