#ifndef MUDUO_NET_TIMERID_H
#define MUDUO_NET_TIMERID_H

#include "muduo/base/copyable.h"

namespace muduo{

namespace net{

class Timer;

// 一个用于取消定时器的不透明标识符。
class TimerId : public muduo::copyable{
public:
    TimerId()
      : timer_(NULL),
        sequence_(0){}

    TimerId(Timer* timer, int64_t seq)
        : timer_(timer),
        sequence_(seq){}

    // default copy-ctor, dtor and assignment are okay

    friend class TimerQueue;

private:
    Timer* timer_;
    int64_t sequence_;  // sequence: 序列
};

}   // namespace net

}   // namespace muduo

#endif  // MUDUO_NET_TIMERID_H