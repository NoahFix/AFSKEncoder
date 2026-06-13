//
// Created by NoahFix on 2025/12/4.
//

#ifndef GOERTZEL_UNTILS_H
#define GOERTZEL_UNTILS_H
#include <fftw3.h>
#include <cmath>
#include <vector>
#include <iostream>
#include <sndfile.h>
#include <thread>
#include <portaudio.h>
#include <liquid/liquid.h>
#include <unistd.h>
#include "RingBuffer.h"
#include "GardnerSynchronizer.h"
#include "Server.h"
#include "Context.h"

const int N_RINGBUFFER = 256;

struct FloatBlock {
    FloatBlock(float (*arr)[256]) {
        for (int i = 0; i < 256; ++i) {
            data[i] = (*arr)[i];
        }
    }
    FloatBlock() = default;

    static const int size = 256;
    float data[256]{};
};

// 1. 定义一个专门管理采集状态的上下文结构体
struct AudioCaptureContext {
    // Highpass filter for real numbers
    iirfilt_rrrf hp;
    RingBuffer<FloatBlock, N_RINGBUFFER> ringBuffer{};

    // 将原本的 static 变量移到这里，跟随时钟生命周期
    FloatBlock currentBlock{};
    size_t writePtr = 0;

    // 用原子变量记录错误，让主线程去打印，避免阻塞回调
    std::atomic<uint64_t> overflowCount{0};
};

/**
 * @brief Read a WAV file and return float samples of the file
 */
std::vector<float> getFromWAV(const std::string& path) {
    SF_INFO info;
    SNDFILE* file = sf_open(path.c_str(), SFM_READ, &info);

    if (file == nullptr) {
        printf("File '%s' doesn't exist!\n", path.c_str());
        exit(-1);
    }
    std::vector<float> data(info.frames * info.channels);
    sf_read_float(file, data.data(), (int)data.size());

    sf_close(file);

    return data;
}

/**
 * @brief Open and start a input/output audio stream
 */
PaStream* openAudioStream(const char *specifiedDeviceName, PaStreamCallback callback, void *callbackArg, bool useAsInput) {
    PaStreamParameters audioStreamParameters;
    int numDevices;
    numDevices = Pa_GetDeviceCount();
    if( numDevices < 0 ) {
        throw std::runtime_error("Can't read device list");
    }
    const PaDeviceInfo *deviceInfo;
    int outDevNum = -1;
    for(int i = 0; i < numDevices; i++) {
        deviceInfo = Pa_GetDeviceInfo(i);
        printf("%s\n", deviceInfo->name);
        if (::strcmp(deviceInfo->name, specifiedDeviceName) == 0) {
            outDevNum = i;
            break;
        }
    }
    if (outDevNum == -1)
        throw std::runtime_error("Specified device not found!");

    bzero(&audioStreamParameters, sizeof(audioStreamParameters)); //not necessary if you are filling in all the fields
    audioStreamParameters.channelCount = 1;
    audioStreamParameters.device = outDevNum;
    audioStreamParameters.hostApiSpecificStreamInfo = nullptr;
    audioStreamParameters.sampleFormat = paFloat32;
    audioStreamParameters.suggestedLatency = Pa_GetDeviceInfo(outDevNum)->defaultLowOutputLatency;
    audioStreamParameters.hostApiSpecificStreamInfo = nullptr; //See you specific host's API docs for info on using this field

    PaStream *audioStream;
    int err = Pa_OpenStream(
            &audioStream,
            useAsInput ? &audioStreamParameters : nullptr,
            useAsInput ? nullptr : &audioStreamParameters,
            48000,
            256,
            paNoFlag, //flags that can be used to define dither, clip settings and more
            callback, //your callback function
            callbackArg); //data to be passed to callback. In C++, it is frequently (void *)this
    if (err) {
        throw std::runtime_error("Failed to open: " + std::string(specifiedDeviceName));
    }

    err = Pa_StartStream(audioStream);
    if (err != paNoError) {
        std::cerr << "Start stream failed: "
                  << Pa_GetErrorText(err)
                  << std::endl;

        Pa_CloseStream(audioStream);
        Pa_Terminate();
        throw std::runtime_error("Failed to start PortAudio stream");
    }

    return audioStream;
}

void exitSignCall(int sig) {
    publicContext.shouldExit = true;
}

#endif //GOERTZEL_UNTILS_H
