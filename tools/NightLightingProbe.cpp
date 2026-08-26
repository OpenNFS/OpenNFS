#include "../src/Renderer/Shaders/ShaderSet.h"
#include <GLFW/glfw3.h>
#include <g3log/logworker.hpp>
#include <array>
#include <iostream>

int main() {
    GLFWwindow *window=nullptr;
    try {
        auto worker=g3::LogWorker::createLogWorker(); g3::initializeLogging(worker.get());
        if (!glfwInit()) throw std::runtime_error("Cannot initialize GLFW");
        glfwWindowHint(GLFW_VISIBLE,GLFW_FALSE);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,3); glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,3);
        glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);
        window=glfwCreateWindow(32,32,"Night lighting verification",nullptr,nullptr);
        if (!window) throw std::runtime_error("Cannot create hidden context");
        glfwMakeContextCurrent(window); glewExperimental=GL_TRUE;
        if (glewInit()!=GLEW_OK) throw std::runtime_error("Cannot initialize GLEW");
        while (glGetError()!=GL_NO_ERROR) {}
        {
            ShaderSet shaders; shaders.SetVersion("330"); shaders.SetPreambleFile("../shaders/ShaderPreamble.h");
            auto program=shaders.AddProgramFromExts({"../test/render/TrackLightingProbe.vert","../shaders/TrackShader.frag"});
            shaders.UpdatePrograms();
            if (!program || !*program) throw std::runtime_error("Track shader failed to compile/link");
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
            glViewport(0,0,32,32);
            auto pixel=[&] { std::array<unsigned char,4> value; glDrawArrays(GL_TRIANGLES,0,3); glReadPixels(16,16,1,1,GL_RGBA,GL_UNSIGNED_BYTE,value.data()); return value; };
            auto const unlit=pixel();
            glUniform3f(glGetUniformLocation(*program,"spotlightPosition[0]"),0,0,1);
            glUniform3f(glGetUniformLocation(*program,"spotlightDirection[0]"),0,0,-1);
            glUniform3f(glGetUniformLocation(*program,"spotlightColour[0]"),1,1,1);
            glUniform1f(glGetUniformLocation(*program,"spotlightInnerCutOff[0]"),.95f);
            glUniform1f(glGetUniformLocation(*program,"spotlightOuterCutOff[0]"),.8f);
            auto const lit=pixel();
            glUniform3f(glGetUniformLocation(*program,"spotlightColour[0]"),0,0,0);
            auto const restored=pixel();
            if (unlit[0]<50 || unlit[0]>52 || lit[0]<=unlit[0] || restored!=unlit)
                throw std::runtime_error("Classic lighting did not preserve base colour and respond to headlight toggle");
            if (glGetError()!=GL_NO_ERROR) throw std::runtime_error("Lighting probe GL error");
            std::cout<<"Classic track: base="<<unsigned(unlit[0])<<", headlight="<<unsigned(lit[0])<<", restored="<<unsigned(restored[0])<<'\n';
            // Both modes must retain baked ambient once, and a headlight must
            // illuminate even a surface whose baked ambient is exactly black.
            std::array<float,16> outsideShadow{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,2,1};
            for (int i=0;i<3;++i) {
                auto const name="lightSpaceMatrices["+std::to_string(i)+"]";
                glUniformMatrix4fv(glGetUniformLocation(*program,name.c_str()),1,GL_FALSE,outsideShadow.data());
            }
            glUniform3f(glGetUniformLocation(*program,"cameraPosition"),0,0,2);
            for (int classic : {0,1}) {
                glUniform1i(glGetUniformLocation(*program,"useClassic"),classic);
                glUniform1f(glGetUniformLocation(*program,"probeAmbient"),.2f);
                auto const base=pixel();
                if (base[0]<50 || base[0]>52) throw std::runtime_error("Baked ambient was multiplied twice");
                glUniform1f(glGetUniformLocation(*program,"probeAmbient"),0.f);
                auto const dark=pixel();
                glUniform3f(glGetUniformLocation(*program,"spotlightColour[0]"),1,1,1);
                auto const beam=pixel();
                if (dark[0]!=0 || beam[0]<200) throw std::runtime_error("Headlight cannot illuminate black ambient");
                glUniform3f(glGetUniformLocation(*program,"spotlightColour[0]"),0,0,0);
                if (pixel()!=dark) throw std::runtime_error("Headlight toggle did not restore darkness");
                std::cout<<"Mode "<<classic<<": ambient="<<unsigned(base[0])<<", black="<<unsigned(dark[0])
                         <<", headlight="<<unsigned(beam[0])<<'\n';
            }
            glDeleteTextures(1,&texture); glDeleteVertexArrays(1,&vao);
        }
        glfwDestroyWindow(window); glfwTerminate();
    } catch (std::exception const &error) {
        if (window) glfwDestroyWindow(window);
        glfwTerminate(); std::cerr<<error.what()<<'\n'; return 1;
    }
}
