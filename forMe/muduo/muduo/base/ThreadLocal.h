#ifndef MUDUO_BASE_THREADLOCAL_H
#define MUDUO_BASE_THREADLOCAL_H

#include "muduo/base/Mutex.h"
#include "muduo/base/noncopyable.h"

#include <pthread.h>

namespace muduo{

template<typename T>
class ThreadLocal : noncopyable{
public:
    ThreadLocal(){
        // pthread_key_create(&key, destructor)可以关联一个可选的析构函数，
        // 当线程退出时, 系统会自动调用它来释放该线程绑定的数据
        MCHECK(pthread_key_create(&pkey_, &ThreadLocal::destructor));
    }

    ~ThreadLocal(){
        // 释放键本身, 不会自动释放各个线程绑定的具体数据
        MCHECK(pthread_key_delete(pkey_));
    }

    T& value(){
        T* perThreadValue = static_cast<T*>(pthread_getspecific(pkey_));
        if (!perThreadValue){
            T* newObj = new T();
            MCHECK(pthread_setspecific(pkey_, newObj));
            perThreadValue = newObj;
        }
        return *perThreadValue;
    }

private:
    static void destructor(void *x){
        T* obj = static_cast<T*>(x);
        // 检查T: 对不完整类型执行 delete 是未定义行为, sizeof(T) 会直接报错
        // 以下两行可改为 static_assert(sizeof(T) > 0, "T must be complete");
        typedef char T_must_be_complete_type[sizeof(T) == 0 ? -1 : 1];
        T_must_be_complete_type dummy; (void) dummy;
        delete obj;
    }

    // 所有线程都能看到并使用它, 但通过这把钥匙存取的数据却是每个线程私有的
    pthread_key_t pkey_;
    /*
    设置值: pthread_setspecific(key, value)
        将 value（一个 void* 指针）绑定到当前线程的 key 上
    获取值: pthread_getspecific(key)
        获取当前线程在 key 上绑定的那个指针。
    */
};

}   // namespace muduo

#endif  // MUDUO_BASE_THREADLOCAL_H