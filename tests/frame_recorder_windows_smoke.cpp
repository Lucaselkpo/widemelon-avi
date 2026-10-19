// Copyright (C) 2026 WideMelon contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "FrameRecorder.h"
#include "WideMelon.h"
#include <QCoreApplication>
#include <cmath>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <iterator>


// Isolate the platform-neutral composition/pending-frame logic from the
// runner's display driver. The resulting MP4 is decoded by the native codec
// smoke test; the actual renderer remains the application's classic OpenGL.
static std::vector<uint8_t> texturePixels;
static int layerIndex=0;
static void APIENTRY getInteger(GLenum key,GLint* value){*value=key==GL_PACK_ALIGNMENT?4:0;}
static void APIENTRY attach(GLenum,GLenum,GLuint,GLint,GLint layer){layerIndex=layer;}
static void APIENTRY readBuffer(GLenum){}
static GLenum APIENTRY status(GLenum){return GL_FRAMEBUFFER_COMPLETE;}
static GLenum APIENTRY error(){return GL_NO_ERROR;}
static void APIENTRY identifiers(GLsizei n,GLuint* ids){for(int i=0;i<n;i++)ids[i]=i+1;}
static void APIENTRY bind(GLenum,GLuint){}
static void APIENTRY pixelStore(GLenum,GLint){}
static void APIENTRY removeIds(GLsizei,const GLuint*){}
static void APIENTRY readPixels(GLint x,GLint y,GLsizei w,GLsizei h,GLenum format,GLenum,void* target){
 const int bpp=format==GL_BGRA?4:3,stride=(w*bpp+3)/4*4;
 for(int row=0;row<h;row++)for(int col=0;col<w;col++){
  auto* src=texturePixels.data()+((layerIndex*192+y+row)*448+x+col)*4;
  auto* dst=static_cast<uint8_t*>(target)+row*stride+col*bpp;
  std::copy(src,src+bpp,dst);
 }
}
static void setupReadback(){
 glGetIntegerv=getInteger;glFramebufferTextureLayer=attach;glReadBuffer=readBuffer;
 glCheckFramebufferStatus=status;glReadPixels=readPixels;glGetError=error;
 glGenFramebuffers=identifiers;glBindFramebuffer=bind;glBindBuffer=bind;
 glPixelStorei=pixelStore;glDeleteFramebuffers=removeIds;
}


int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    if (argc != 2 || WideMelon::Width() != 448) return 1;
    setupReadback();
    texturePixels.assign(448 * 192 * 2 * 4, 0);
    auto& pixels=texturePixels;
    for (int layer = 0; layer < 2; ++layer) for (int y = 0; y < 192; ++y) for (int x = 0; x < 448; ++x)
    {
        auto* p = pixels.data() + ((layer * 192 + y) * 448 + x) * 4;
        p[0] = layer ? 255 : 0; p[2] = layer ? 0 : 255; p[3] = 255;
        if (layer && (x < 96 || x >= 352)) { p[0] = 0; p[1] = p[2] = 255; }
    }
    const GLuint texture=1;
    const FrameRecorder::Screens modes[] = {FrameRecorder::Screens::Top, FrameRecorder::Screens::Bottom, FrameRecorder::Screens::Both};
    const char* names[] = {"top", "bottom", "both"};
    for (int kind = 0; kind < 2; ++kind) for (int mode = 0; mode < 3; ++mode)
    {
        const bool mp4 = kind == 1;
        QString path = QString::fromUtf8(argv[1]) + "/capture_" + names[mode] + (mp4 ? ".mp4" : ".avi");
        FrameRecorder recorder;
        if (!recorder.start(path, modes[mode], 448, 192, mp4 ? FrameRecorder::Format::MP4 : FrameRecorder::Format::AVI))
        { std::cerr << recorder.lastError().toStdString(); return 4; }
        int64_t samples = 0;
        for (int frame = 0; frame < 18; ++frame)
        {
            const int64_t end = std::llround((frame + 1) * 10000.0 * 48000 / 598261);
            std::vector<int16_t> audio(size_t(end - samples) * 2);
            for (int64_t n = samples; n < end; ++n)
                audio[(n - samples) * 2] = audio[(n - samples) * 2 + 1] = std::sin(n * 6.283185307179586 * 440 / 48000) * 12000;
            if (!recorder.prepareFrame(mp4 ? audio.data() : nullptr, mp4 ? audio.size() / 2 : 0) ||
                !recorder.captureTexture(texture, 448, 192)) return 5;
            // Additional window paints must never create duplicate movie frames.
            if (recorder.captureTexture(texture, 448, 192) || !recorder.isRecording()) return 6;
            samples = end;
        }
        recorder.stop();
        if (!recorder.lastError().isEmpty()) { std::cerr << recorder.lastError().toStdString(); return 7; }
        if (!mp4)
        {
            std::ifstream file(path.toStdString(), std::ios::binary);
            std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)), {});
            const uint8_t marker[] = {'0','0','d','b'};
            auto chunk = std::search(bytes.begin(), bytes.end(), marker, marker + 4);
            if (chunk == bytes.end()) return 8;
            const size_t start = chunk - bytes.begin() + 8;
            const int width = mode == 1 ? 256 : 448, height = mode == 2 ? 384 : 192;
            const int stride = ((width * 3 + 3) / 4) * 4;
            auto top = bytes.data() + start + (height - 1) * stride + width / 2 * 3;
            auto bottom = bytes.data() + start + width / 2 * 3;
            if (top[mode == 1 ? 0 : 2] != 255 || bottom[mode == 0 ? 2 : 0] != 255) return 9;
        }
    }
    std::cout << "AVI/MP4 top, bottom, both: correct order, crop and one frame per emulation step\n";
}
