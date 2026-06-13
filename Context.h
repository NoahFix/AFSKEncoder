//
// Created by NoahFix on 2026/6/13.
//

#ifndef GOERTZEL_CONTEXT_H
#define GOERTZEL_CONTEXT_H

class Context {
private:
    Context() = default;
public:
    Context &operator=(const Context &) = delete;
    Context(const Context&) = delete;
    static Context &getInstance() {
        static Context context;
        return context;
    }

    bool shouldExit = false;
};

inline Context& publicContext = Context::getInstance();
#endif //GOERTZEL_CONTEXT_H
