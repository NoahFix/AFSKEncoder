
#include <vector>
#include <iostream>
#include "utils.h"
#include <liquid/liquid.h>
#include <cmath>
#include <sys/fcntl.h>
#include <unistd.h>
#include "GardnerSynchronizer.h"
#include "DC_Blocker.h"


int main() {
    auto samples = getFromWAV("/Users/noahfix/out.wav");

    // 低通
//    float fc2 = 13000.0 / 48000.0;
//    unsigned int h_len_2 = 257;
//    float h_2[h_len_2];
//    liquid_firdes_kaiser(h_len_2,
//                         fc2,
//                         60,
//                         0,
//                         h_2);
//    firfilt_rrrf q2 = firfilt_rrrf_create(h_2, h_len_2);
//    firfilt_rrrf_execute_block(q2, samples.data(), samples.size(), samples.data());

    // 这里进行了希尔伯特变化，去除fc0低通后，效果就很好了
    firhilbf hib = firhilbf_create(61, 60);
    size_t hib_size = samples.size() / 2;
    std::vector<liquid_float_complex> hib_out(hib_size);
    // 变化后，采样率降低到24000
    firhilbf_decim_execute_block(hib, samples.data(), hib_size, hib_out.data());

    std::vector<float> frequencyDemod(hib_size);
    liquid_float_complex last = {1, 0};
//    int ptr = 0;
//    for (const auto &item: hib_out) {
//        float mag = std::sqrt(last.imag * last.imag + last.real * last.real) *
//                    std::sqrt(item.imag * item.imag + item.real * item.real);
//        frequencyDemod[ptr++] =(mag != 0 ? (float)std::acos((last.real * item.real + last.imag * item.imag) / mag) : 0);
//
//        last = item;
//    }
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
        item = item * 10.0f - 1.5f;
    }

    int fd = open("/tmp/data", O_WRONLY);
    if (fd == -1) {
        std::cerr << "Failed to open FIFO for reading\n";
        return 1;
    } else {
        printf("Pipe open\n");
    }
    // Gardner 符号同步
    char symbol[] = {0, 1};
    GardnerSynchronizer synchronizer(20);
    for (const auto &item: frequencyDemod) {
        float bitFreq;
        bool available = synchronizer.process_sample(item, bitFreq);
        if (available) {
            printf("%d", bitFreq < 0 ? 0 : 1);
            write(fd, bitFreq < 0 ? &symbol[0] : &symbol[1], 1);
        }
    }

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

    std::cout << "\nDone." << std::endl;
    return 0;
}
