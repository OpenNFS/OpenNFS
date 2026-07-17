#include "../src/Renderer/Shaders/ShaderSet.h"
#include "../src/Renderer/FogParameters.h"
#include <GLFW/glfw3.h>
#include <iostream>
#include <stdexcept>

int main() {
    GLFWwindow *window=nullptr;
    try {
        if (!glfwInit()) throw std::runtime_error("Cannot initialize GLFW");
        glfwWindowHint(GLFW_VISIBLE,GLFW_FALSE);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,3); glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,3);
        glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);
        window=glfwCreateWindow(32,32,"Fog probe",nullptr,nullptr);
        if (!window) throw std::runtime_error("Cannot create hidden context");
        glfwMakeContextCurrent(window); glewExperimental=GL_TRUE;
        if (glewInit()!=GLEW_OK) throw std::runtime_error("Cannot initialize GLEW");
        while (glGetError()!=GL_NO_ERROR) {}
        {
            ShaderSet shaders; shaders.SetVersion("330"); shaders.SetPreambleFile("../shaders/ShaderPreamble.h");
            auto program=shaders.AddProgramFromExts({"../test/render/TrackLightingProbe.vert","../shaders/TrackShader.frag"});
            auto car=shaders.AddProgramFromExts({"../shaders/CarShader.vert","../shaders/CarShader.frag"});
            auto skid=shaders.AddProgramFromExts({"../shaders/SkidMarkShader.vert","../shaders/SkidMarkShader.frag"});
            shaders.UpdatePrograms();
            if (!*program || !*car || !*skid) throw std::runtime_error("Fog shaders failed to compile/link");
            GLuint vao,texture; glGenVertexArrays(1,&vao); glBindVertexArray(vao);
            glGenTextures(1,&texture); glBindTexture(GL_TEXTURE_2D_ARRAY,texture);
            std::array<unsigned char,4> white{255,255,255,255};
            glTexImage3D(GL_TEXTURE_2D_ARRAY,0,GL_RGBA8,1,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,white.data());
            glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
            glUseProgram(*program);
            glUniform1i(glGetUniformLocation(*program,"textureArray"),0);
            glUniform1i(glGetUniformLocation(*program,"shadowMapArray"),1);
            glUniform1i(glGetUniformLocation(*program,"useClassic"),1);
            glUniform1i(glGetUniformLocation(*program,"fogEnabled"),1);
            glUniform3f(glGetUniformLocation(*program,"fogColour"),0,.2f,1);
            glViewport(0,0,32,32);
            auto pixel=[&](float depth) {
                glUniform1f(glGetUniformLocation(*program,"probeDepth"),depth);
                std::array<unsigned char,4> value;
                glDrawArrays(GL_TRIANGLES,0,3);
                glReadPixels(16,16,1,1,GL_RGBA,GL_UNSIGNED_BYTE,value.data());
                return value;
            };
            unsigned checks=0;
            for (int range=5;range<=500;range+=5) {
                OpenNFS::FogParameters fog; fog.SetRange(range);
                glUniform1fv(glGetUniformLocation(*program,"fogTable"),64,fog.table.data());
                for (unsigned i=0;i<64;++i) {
                    auto const value=pixel(OpenNFS::GlideFog::Depth(i));
                    float const amount=fog.table[i];
                    std::array<float,4> expected{51*(1-amount),51,51+204*amount,255};
                    for (unsigned channel=0;channel<4;++channel)
                        if (std::abs(value[channel]-expected[channel])>1.1f)
                            throw std::runtime_error("Fog pixel disagrees with original table entry");
                    ++checks;
                    if (i<63) {
                        float const reciprocalMidpoint=2.f/(1.f/OpenNFS::GlideFog::Depth(i)+1.f/OpenNFS::GlideFog::Depth(i+1));
                        auto const midpoint=pixel(reciprocalMidpoint);
                        float const middleAmount=(fog.table[i]+fog.table[i+1])*.5f;
                        std::array<float,4> middleExpected{51*(1-middleAmount),51,51+204*middleAmount,255};
                        for (unsigned channel=0;channel<4;++channel)
                            if (std::abs(midpoint[channel]-middleExpected[channel])>1.1f)
                                throw std::runtime_error("Fog interpolation is not linear in reciprocal depth");
                        ++checks;
                    }
                }
            }
            glUniform1i(glGetUniformLocation(*program,"fogEnabled"),0);
            auto const clear=pixel(10000);
            if (clear!=std::array<unsigned char,4>{51,51,51,255})
                throw std::runtime_error("Disabled fog changed track colour");
            if (glGetError()!=GL_NO_ERROR) throw std::runtime_error("Fog GL error");
            glDeleteTextures(1,&texture); glDeleteVertexArrays(1,&vao);
            std::cout<<checks<<" table-anchor/interpolation pixels passed; disabled fog unchanged; car/skid shaders linked\n";
        }
        glfwDestroyWindow(window); glfwTerminate();
        return 0;
    } catch (std::exception const &error) {
        if (window) glfwDestroyWindow(window);
        glfwTerminate(); std::cerr<<error.what()<<'\n'; return 1;
    }
}
