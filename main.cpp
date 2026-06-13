#include <vector>
#include <iostream>
#include "utils.h"
#include <liquid/liquid.h>
#include <cmath>
#include <sys/fcntl.h>
#include <cstddef>
#include <unistd.h>
#include "GardnerSynchronizer.h"
#include "DC_Blocker.h"
#include "ThreadMain.h"
#include "Context.h"
#include <csignal>

// 原本希尔伯特出来的方波是极度标准的
// 但是现在方波上有巨大的锯齿突变，或许考虑引入带通滤波

int main() {
    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, exitSignCall);
    signal(SIGTERM, exitSignCall);

    // 连接不同线程使用的RingBuffer
    RingBuffer<FloatBlock, N_RINGBUFFER> ringBuffer_main_gar;
    RingBuffer<float, 24000> ringBuffer_main_dash;

    // Highpass filter for environmental audio
    iirfilt_rrrf hp =
            iirfilt_rrrf_create_prototype(
                    LIQUID_IIRDES_BUTTER,
                    LIQUID_IIRDES_HIGHPASS,
                    LIQUID_IIRDES_SOS,
                    4,
                    11000.0f / 48000.0f,
                    0.0f,
                    1.0f,
                    60.0f);

    // Initializing PortAudio
    {
        PaError err;
        err = Pa_Initialize();
        if (err != paNoError) {
            std::cerr << "PortAudio init failed: "
                      << Pa_GetErrorText(err)
                      << std::endl;
            return 1;
        }
    }


    // Necessary arguments for audio capturing callback to run and transmit samples data
    AudioCaptureContext audioCaptureContext = {.hp = hp};
    // 音频输入流
    PaStream* stream = openAudioStream("MacBook Pro麦克风", audioCapturingCallback, &audioCaptureContext, true);
//    err = Pa_OpenDefaultStream(
//            &stream,
//            1,                  // 输入通道数
//            0,                  // 输出通道数
//            paFloat32,          // float PCM
//            48000,
//            512,
//            audioCapturingCallback,
//            &audioCaptureContext);
//
//    if (err != paNoError) {
//        std::cerr << "Open stream failed: "
//                  << Pa_GetErrorText(err)
//                  << std::endl;
//
//        Pa_Terminate();
//        return 1;
//    }

    // Open FIFO pipe of UNIX to pass binary data to upper process
    int fd = 0;
//    fd =open("/tmp/data", O_WRONLY);
//    if (fd == -1) {
//        std::cerr << "Failed to open FIFO for reading\n";
//        return 1;
//    } else {
//        printf("FIFO pipe open\n");
//    }

    // Start a thread for Gardner sync algorithm
    std::thread gardnerThread(gardnerCallback, std::ref(ringBuffer_main_gar), fd, std::ref(ringBuffer_main_dash));

    // Start a thread for sending samples to a outer plot drawing application by TCP
    std::thread plotThread(plotCallback, std::ref(ringBuffer_main_dash));

//    auto samples = getFromWAV("/Users/noahfix/out.wav");
    // Create hilbert filter for freq discrimination
    firhilbf hib = firhilbf_create(61, 60);

    liquid_float_complex last = {1, 0};
    // TODO: De-while true
    while (!publicContext.shouldExit) {
        FloatBlock rawAudioBlock{};

        // TODO: sleep or rawAudioBlock here not continue directly
        // Pick data from audio capturing thread
        if (!audioCaptureContext.ringBuffer.pop(rawAudioBlock))
            continue;

        // Process overflow warning from audio capturing thread
        if (audioCaptureContext.overflowCount) {
            printf("mic -> main: Buffer overflow!\n");
            audioCaptureContext.overflowCount = 0;
        }

        // Continuous hilbert trans
        liquid_float_complex hib_out[FloatBlock::size];
        for (int i = 0; i < FloatBlock::size; ++i) {
            ringBuffer_main_dash.push(rawAudioBlock.data[i] * 10);
            firhilbf_r2c_execute(hib, rawAudioBlock.data[i], &hib_out[i]);
        }

        // Frequency discrimination
        float frequencyDemod[FloatBlock::size];
        for (size_t i = 0; i < FloatBlock::size; i++) {
            liquid_float_complex cur = hib_out[i];

            float angular = atan2f(
                    last.real * cur.imag - last.imag * cur.real,
                    last.real * cur.real + last.imag * cur.imag
            );

            frequencyDemod[i] = angular;

            last = cur;
        }

        for (auto &item: frequencyDemod) {
            // 重新分布方波，确保在0上下波动
            // Bell预设
//        item = item * 100 + 268;
            // 高频预设
            item = (item - 0.15f) / 1.5f - 1;
        }

        // Thread output: square wave to Gardner thread
        if (!ringBuffer_main_gar.push({&frequencyDemod})) printf("main -> gar: Ring buffer is full!\n");
    }

    // 停止
    Pa_StopStream(stream);
    Pa_CloseStream(stream);
    Pa_Terminate();

    gardnerThread.join();

    std::cout << "\nDone." << std::endl;
    return 0;
}