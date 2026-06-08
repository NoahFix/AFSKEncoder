//
// Created by NoahFix on 2026/1/3.
//

/*
    原理直觉: 如果定时是准确的，中间采样点 $n-1/2$ 应该正好落在信号波形的过零点上（幅度为0），此时误差 $e(n)$ 为0。
    如果定时偏移，中间点偏离过零点，其幅度正负号与前后采样点的差值相乘，就能指示出定时是“早了”还是“晚了”。
 * */

#ifndef GOERTZEL_GARDNERSYNCHRONIZER_H
#define GOERTZEL_GARDNERSYNCHRONIZER_H

#include <complex>
#include <vector>
#include <cmath>

inline float sign(float x) {
    if (x > 0)
        return 1;
    else if (x == 0)
        return 0;
    else
        return -1;
}

class GardnerSynchronizer {
private:
    // ========================
    // 定时环路状态
    // ========================
    float mu = 0.0f;          // 定时相位 [0,1)
    float omega;              // 定时频率 (samples per symbol 的倒数)
    float omega_nominal;      // 理想值
    float prev_input = 0;
    float error_lp = 0;

    // ========================
    // 环路参数（需要调）
    // ========================
    float kp_lock;
    float ki_lock;
    float kp_track;
    float ki_track;
    float kp;                 // 比例增益
    float ki;                 // 积分增益

    // ========================
    // Gardner TED 所需样本
    // ========================
    float last_symbol = 0.0f; // x[k-1]
    float mid_sample  = 0.0f; // x[k-1/2]
    float curr_sample = 0.0f; // x[k]

public:
    explicit GardnerSynchronizer(float samples_per_symbol) {
        // 理论上，一个采样点代表的时钟步幅
        omega_nominal = 1.0f / samples_per_symbol;
        omega = omega_nominal;

        // 经验值
        // 快锁定反馈参数
        kp_track = 0.0005f;
        ki_track = 0.00002f;
        // 慢追踪反馈参数，7倍关系
        kp_lock = kp_track / 7;
        ki_lock = ki_track / 7;
        // kp和ki是目前采用的反馈参数
        kp = kp_track;
        ki = ki_track;
    }

    // ======================================================
    // 每输入一个样本调用一次
    // 返回 true 表示输出了一个“符号采样点”
    // ======================================================
    bool process_sample(float data_in, float& symbol_out)
    {
        bool symbol_available = false;

        // 上一个符号的输入的时间点，用于线性插值
        float prev_mu = mu;

        // ========================
        // 推进采样时钟
        // ========================
        mu += omega;

        // ------------------------
        // 半符号点（Gardner 中点）
        // ------------------------
        if (prev_mu < 0.5f && mu >= 0.5f) {
            // 进行线性插值
            float t = (0.5f - prev_mu) / (mu - prev_mu);
            mid_sample = prev_input + t * (data_in - prev_input);
        }

        // ------------------------
        // 符号采样点
        // ------------------------
        if (mu >= 1.0f) {
            // 进行线性插值
            float t = (1.0f - prev_mu) / (mu - prev_mu);
            curr_sample = prev_input + t * (data_in - prev_input);
            // 重置时钟
            mu -= 1.0f;

            if ((last_symbol > 0 && curr_sample > 0) || (last_symbol < 0 && curr_sample < 0)) {
                // 符号没有反转，不更新时钟，防止符号内噪声干扰
            } else {
                // 符号反转，有零点，可以更新时钟

                // ========================
                // TED，误差计算
                // ========================
                // 符号化 Sign-Gardner，sign()减少抖动
                float error = mid_sample * (sign(curr_sample) - sign(last_symbol)) / 2;
                error_lp = 0.0f * error_lp + 1.0f * error;

                // 两套参数，快锁track和满追lock，防止锁定后的噪声扰乱时钟
//                if (std::fabs(error_lp) < 40) {
//                    kp = kp_lock;
//                    ki = ki_lock;
//                } else {
//                    kp = kp_track;
//                    ki = ki_track;
//                }
                kp = kp_track;
                ki = ki_track;

                // ========================
                // 应用矫正
                // ========================
                omega += ki * error_lp;          // 校正步幅
                mu    += kp * error_lp;          // 微调时钟

                // ========================
                // 频率保护（±10%）
                // ========================
                float omega_min = omega_nominal * 0.9f;
                float omega_max = omega_nominal * 1.1f;
                if (omega < omega_min) omega = omega_min;
                if (omega > omega_max) omega = omega_max;
            }

            // ========================
            // 输出和更新
            // ========================
            symbol_out = curr_sample;
            last_symbol = curr_sample;
            symbol_available = true;
        }

        prev_input = data_in;
        return symbol_available;
    }
};


#endif //GOERTZEL_GARDNERSYNCHRONIZER_H
