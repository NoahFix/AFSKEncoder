//
// Created by NoahFix on 2026/1/4.
//

#ifndef GOERTZEL_DC_BLOCKER_H
#define GOERTZEL_DC_BLOCKER_H

class DC_Blocker {
private:
    float alpha;
    float x_prev = 0;
    float y_prev = 0;
public:
    explicit DC_Blocker(float alpha): alpha(alpha) {}
    float process(float x) {
        float y = x - x_prev + alpha * y_prev;
        x_prev = x;
        y_prev = y;

        return y;
    }

    void process_block(float *from, float *to, size_t n) {
        for (int i = 0; i < n; ++i) {
            to[i] = process(from[i]);
        }
    }
};

#endif //GOERTZEL_DC_BLOCKER_H
