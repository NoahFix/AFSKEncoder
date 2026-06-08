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


// 原本希尔伯特出来的方波是极度标准的
// 但是现在方波上有巨大的锯齿突变，或许考虑引入带通滤波

int main() {
    // 创建 IIR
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
    RingBuffer<FloatBlock_half, N_RINGBUFFER> ringBuffer_main_gar;

    PaError err;
    // 初始化 PortAudio
    err = Pa_Initialize();
    if (err != paNoError) {
        std::cerr << "PortAudio init failed: "
                  << Pa_GetErrorText(err)
                  << std::endl;
        return 1;
    }

    AudioCaptureContext audioCaptureContext = {
            .hp = hp
    };
    PaStream* stream;
    // 打开默认输入设备
    err = Pa_OpenDefaultStream(
            &stream,
            1,                  // 输入通道数
            0,                  // 输出通道数
            paFloat32,          // float PCM
            48000,
            512,
            audioCallback,
            &audioCaptureContext);

    if (err != paNoError) {
        std::cerr << "Open stream failed: "
                  << Pa_GetErrorText(err)
                  << std::endl;

        Pa_Terminate();
        return 1;
    }

    int fd = open("/tmp/data", O_WRONLY);
    if (fd == -1) {
        std::cerr << "Failed to open FIFO for reading\n";
        return 1;
    } else {
        printf("Pipe open\n");
    }

    RingBuffer<float, 24000> ringBuffer_main_dash;

    std::thread gardnerThread(gardnerCallback, std::ref(ringBuffer_main_gar), fd, std::ref(ringBuffer_main_dash));


    // 开始采集
    err = Pa_StartStream(stream);
    if (err != paNoError) {
        std::cerr << "Start stream failed: "
                  << Pa_GetErrorText(err)
                  << std::endl;

        Pa_CloseStream(stream);
        Pa_Terminate();
        return 1;
    }


    // 音频输出，用于监视滤波情况
//    std::thread plotThread(monitorSender, std::ref(ringBuffer_main_dash));

    auto speakerSteam = openSpeaker("BlackHole 16ch", paCallback, &ringBuffer_main_dash);

    err = Pa_StartStream(speakerSteam);
    if (err != paNoError)
    {
        fprintf(stderr, "Start stream error: %s\n",
                Pa_GetErrorText(err));
        Pa_CloseStream(speakerSteam);
        Pa_Terminate();
        return 1;
    }

//    auto samples = getFromWAV("/Users/noahfix/out.wav");
    printf("Program is running...\n");
    firhilbf hib = firhilbf_create(61, 60);
    size_t hib_size = FloatBlock::size / 2;
    liquid_float_complex last = {1, 0};

    while (true) {
        FloatBlock block{};
        FloatBlock_half blockToGar{};

        if (!audioCaptureContext.ringBuffer.pop(block))
            continue;

        if (audioCaptureContext.overflowCount) {
            printf("mic -> main: Buffer overflow!\n");
            audioCaptureContext.overflowCount = 0;
        }

        // 这里进行了希尔伯特变化
        liquid_float_complex hib_out[hib_size];
        firhilbf_decim_execute_block(hib, block.data, hib_size, hib_out);

        float frequencyDemod[hib_size];

        for (size_t i = 0; i < hib_size; i++) {
            liquid_float_complex cur = hib_out[i];

            float phase = atan2f(
                    last.real * cur.imag - last.imag * cur.real,
                    last.real * cur.real + last.imag * cur.imag
            );

            frequencyDemod[i] = phase;

            last = cur;
        }


        for (auto &item: frequencyDemod) {
            // 重新分布方波，确保在0上下波动
            // Bell预设
//        item = item * 100 + 268;
            // 高频预设
            item = (item - 0.15f) / 1.5f;
        }

        for (auto i:frequencyDemod)
            ringBuffer_main_dash.push(i);
        memcpy(blockToGar.data, frequencyDemod, sizeof(frequencyDemod));
        if (!ringBuffer_main_gar.push(blockToGar)) printf("main -> gar: Ring buffer is full!\n");
    }

/*
    SF_INFO sfinfo;
    sfinfo.channels = 1;           // 单声道
    sfinfo.samplerate = 24000;    // 采样率
    sfinfo.format = SF_FORMAT_WAV | SF_FORMAT_PCM_16; // 文件类型 | 编码格式
    auto file = sf_open("ans.wav", SFM_WRITE, &sfinfo);
    sf_write_float(file, frequencyDemod.data(), (int)frequencyDemod.size());
    sf_close(file);

    FILE *fp = fopen("/Users/noahfix/temp.csv", "w");
    for (const auto &item: frequencyDemod) {
        fprintf(fp, "%lf\n", item);
    }
    fclose(fp);

    printf("\nEnd\n");
*/
    // 停止
    Pa_StopStream(stream);
    Pa_CloseStream(stream);
    Pa_StopStream(stream);
    Pa_CloseStream(stream);
    Pa_Terminate();

    std::cout << "\nDone." << std::endl;
    return 0;
}