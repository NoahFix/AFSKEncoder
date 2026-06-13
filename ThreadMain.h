//
// Created by NoahFix on 2026/6/13.
//

#ifndef GOERTZEL_THREADMAIN_H
#define GOERTZEL_THREADMAIN_H
#include "utils.h"
#include "Context.h"

static int audioCapturingCallback(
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

        // Pack 256 floats into a block.The thread only send data when a block is ready
        context.currentBlock.data[context.writePtr++] = filtered;
        if (context.writePtr >= 256) {
            context.writePtr = 0;
            if (!context.ringBuffer.push(context.currentBlock)) context.overflowCount++;
        }
    }

    return paContinue;
}

/**
 * @param fifoFD FD of FIFO pipe to transmit bit stream to another process
 * @param ringBuffer Transmit samples after freq discrimination
 * @param ringBuffer_main_dash Used to provide samples to plot thread which is responsible to send these samples to a plot drawing application
 */
void gardnerCallback(RingBuffer<FloatBlock, N_RINGBUFFER> &ringBuffer, int fifoFD, RingBuffer<float, 24000> &ringBuffer_main_dash) {
    char symbol[] = {0, 1};
    GardnerSynchronizer synchronizer(40);

    while (!publicContext.shouldExit) {
        FloatBlock block{};
        if (!ringBuffer.pop(block)) {
//            printf("Gardner hungry!\n");
            continue;
        }
        // Gardner 符号同步
        for (const auto &item: block.data) {
            float bitFreq;
            bool available = synchronizer.process_sample(item, bitFreq);
            if (available) {
//                write(fifoFD, bitFreq < 0 ? &symbol[0] : &symbol[1], 1);
            }
        }
    }

    printf("Gardner thread exits\n");
}

static int audioOutputCallback(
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

void plotCallback(RingBuffer<float, 24000> &ringBuffer) {
    Server server{};
    server.accept();
    char msgBuffer[1024] = { 0 };
    while (!publicContext.shouldExit) {
        float block;
        if (!ringBuffer.pop(block)) {
            continue;
        }
        sprintf(msgBuffer, "%.2f\n", block);
        if (server.write(msgBuffer, strlen(msgBuffer)) == -1)
            break;
    }

    printf("Plot thread exits\n");
}

#endif //GOERTZEL_THREADMAIN_H
