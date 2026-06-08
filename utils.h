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

const int N_RINGBUFFER = 256;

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

double goertzel(const std::vector<float>& data, double freq, double fs) {
    int N = (int)data.size();

    double k = (N * freq) / fs;         // 允许非整数 bin（FFT 做不到）
    double w = 2.0 * M_PI * k / N;
    double cosine = std::cos(w);
    double sine = std::sin(w);
    double coeff = 2.0 * cosine;

    double q0 = 0, q1 = 0, q2 = 0;

    for (int i = 0; i < N; i++) {
        q0 = coeff * q1 - q2 + data[i];
        q2 = q1;
        q1 = q0;
    }

    // 计算 DFT bin 的实际幅度
    double real = q1 - q2 * cosine;
    double imag = q2 * sine;

    return real * real + imag * imag;  // 返回能量（越大越强）
}

PaStream* openSpeaker(const char *specifiedDeviceName, PaStreamCallback callback, void *callbackArg) {
    PaStreamParameters outputParameters;
    int numDevices;
    numDevices = Pa_GetDeviceCount();
    if( numDevices < 0 ) {
        throw std::runtime_error("Can't read device list");
    }
    const PaDeviceInfo *deviceInfo;
    int outDevNum = -1;
    for(int i = 0; i < numDevices; i++ )
    {
        deviceInfo = Pa_GetDeviceInfo( i );
        if (::strcmp(deviceInfo->name, specifiedDeviceName) == 0) {
            outDevNum = i;
            break;
        }
    }
    if (outDevNum == -1)
        throw std::runtime_error("Specified device not found!");

    bzero( &outputParameters, sizeof( outputParameters ) ); //not necessary if you are filling in all the fields
    outputParameters.channelCount = 1;
    outputParameters.device = outDevNum;
    outputParameters.hostApiSpecificStreamInfo = nullptr;
    outputParameters.sampleFormat = paFloat32;
    outputParameters.suggestedLatency = Pa_GetDeviceInfo(outDevNum)->defaultLowOutputLatency;
    outputParameters.hostApiSpecificStreamInfo = nullptr; //See you specific host's API docs for info on using this field

    PaStream *audioStream;
    int err = Pa_OpenStream(
            &audioStream,
            nullptr,
            &outputParameters,
            48000,
            256,
            paNoFlag, //flags that can be used to define dither, clip settings and more
            callback, //your callback function
            callbackArg); //data to be passed to callback. In C++, it is frequently (void *)this
    if (err) {
        throw std::runtime_error("Failed to open: " + std::string(specifiedDeviceName));
    }

    return audioStream;
}

struct FloatBlock {
    static const int size = 256;
    float data[256];
};

struct FloatBlock_half {
    static const int size = 128;
    float data[128];
};

// 1. 定义一个专门管理采集状态的上下文结构体
struct AudioCaptureContext {
    iirfilt_rrrf hp;
    RingBuffer<FloatBlock, N_RINGBUFFER> ringBuffer;

    // 将原本的 static 变量移到这里，跟随时钟生命周期
    FloatBlock currentBlock;
    size_t writePtr = 0;

    // 用原子变量记录错误，让主线程去打印，避免阻塞回调
    std::atomic<uint64_t> overflowCount{0};
};

static int audioCallback(
        const void* inputBuffer,
        void* outputBuffer,
        unsigned long framesPerBuffer,
        const PaStreamCallbackTimeInfo* timeInfo,
        PaStreamCallbackFlags statusFlags,
        void* userData) {
    const auto* input = static_cast<const float*>(inputBuffer);

    if (!input)
        return paContinue;

    AudioCaptureContext &context = *(AudioCaptureContext*)userData;

    for (unsigned int i = 0; i < framesPerBuffer; ++i) {
        float filtered;

        iirfilt_rrrf_execute(
                context.hp,
                input[i],
                &filtered);

        context.currentBlock.data[context.writePtr++] = filtered;
        if (context.writePtr >= 256) {
            context.writePtr = 0;
            if (!context.ringBuffer.push(context.currentBlock)) context.overflowCount++;
        }
    }

    return paContinue;
}

void gardnerCallback(RingBuffer<FloatBlock_half, N_RINGBUFFER> &ringBuffer, int fifoFD, RingBuffer<float, 24000> &ringBuffer_dash) {
    char symbol[] = {0, 1};
    GardnerSynchronizer synchronizer(20);

    while (true) {
        FloatBlock_half block{};
        if (!ringBuffer.pop(block)) {
//            printf("Gardner hungry!\n");
            continue;
        }
        // Gardner 符号同步
        for (const auto &item: block.data) {
            float bitFreq;
            bool available = synchronizer.process_sample(item, bitFreq);
            if (available) {
                char bit = bitFreq < 0 ? 0 : 1;
                ringBuffer_dash.push(bit);
                printf("%d", bit);
                write(fifoFD, bitFreq < 0 ? &symbol[1] : &symbol[0], 1);
            }
        }
    }
}

static int paCallback(
        const void *inputBuffer,
        void *outputBuffer,
        unsigned long framesPerBuffer,
        const PaStreamCallbackTimeInfo *timeInfo,
        PaStreamCallbackFlags statusFlags,
        void *userData)
{
    auto *out = (float *)outputBuffer;
    auto *ringBuffer = (RingBuffer<float, 24000>*)userData;

    // 尝试读取
    unsigned int i = 0;
    for (; i < framesPerBuffer; ++i) {
        float sample;

        if (ringBuffer->pop(sample))
            out[i] = sample;
        else
            break;
    }

    // 不足部分补零
    for (; i < framesPerBuffer; ++i){
        out[i] = 0.0f;
    }

    return paContinue;
}

void monitorSender(RingBuffer<float, 24000> &ringBuffer) {
    Server server{};
    server.accept();
    char msgBuffer[1024] = { 0 };
    while (true) {
        float block;
        if (!ringBuffer.pop(block)) {
            continue;
        }
        sprintf(msgBuffer, "%.2f\n", block);
        server.write(msgBuffer, strlen(msgBuffer));
    }
}

#endif //GOERTZEL_UNTILS_H
