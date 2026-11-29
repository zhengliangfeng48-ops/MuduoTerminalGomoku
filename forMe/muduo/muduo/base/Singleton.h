#ifndef MUDUO_BASE_SINGLETON_H
#define MUDUO_BASE_SINGLETON_H
/*          Singleton（单例模式） 是一种创建型设计模式, 
核心目标是: 保证一个类在程序运行期间只有一个实例, 并提供一个全局访问点      */

#include "muduo/base/noncopyable.h"

#include <assert.h>
#include <pthread.h>
#include <stdlib.h> // atexit

namespace muduo{

namespace detail{

// This doesn't detect inherited member functions!
// http://stackoverflow.com/questions/1966362/sfinae-to-check-for-inherited-member-functions
/*
1. has_no_destroy 通过 SFINAE 实现的。has_no_destroy 里两个 test 重载：如果 T 里存在名叫 no_destroy 的成员，无论该成员是函数还是变量，decltype(&C::no_destroy) 都是合法类型，那么第一个重载的返回类型 char 会被选中，sizeof 得 1；如果 T 里不存在该成员，模板参数替换会失败，该重载被剔除（SFINAE），于是走 test(...)，返回 int32_t，sizeof 得 4；value 就是据此判断的。（注意注释里的坑：它不检测继承来的成员。）

2. test 只声明、不定义也能用，因为唯一的使用位置是 sizeof(test<T>(0))；它是未求值上下文（unevaluated context），编译器只做类型检查与重载决议，不生成调用、不产生符号，因此不需要函数体。换句话说，这里根本不会真的调用 test。

3. no_destroy 是使用方自己定义的标记，muduo 不提供。通常写成 static void no_destroy();（只声明即可，同理不会被调用）。它表达“这个单例故意不析构”：init() 里看到 value==true 就不注册 ::atexit(destroy)，于是 new 出来的对象在进程退出时泄漏，借此规避静态销毁顺序问题（别的全局对象析构时可能还要用这个单例）。

4. sizeof() 的算式永远返回类型大小，不管括号里是变量、函数调用还是别的表达式；sizeof 是运算符，其操作数不求值，只推导类型。所以它等于 test<T>(0) 的返回类型大小（1 或 4），而不是“函数占多大”。顺带一提，test<T>(0) 里那个 0 是空指针常量，可以转换到成员指针形参，所以换成一个指针实参也行，选 0 只是省事。
*/
template<typename T>
struct has_no_destroy{
    // decltype(x) 关键字可推导出表达式 x 的类型
    // decltype(1.0) b;    // b 的类型是 double
    template <typename C> static char test(decltype(&C::no_destroy));
    template <typename C> static int32_t test(...);
    const static bool value = sizeof(test<T>(0)) == 1;
};

}   // namespace detail

template<typename T>
class Singleton : noncopyable{
public:
    Singleton() = delete;
    ~Singleton() = delete;

    static T& instance(){
        pthread_once(&ponce_, &Singleton::init);
        assert(value_ != NULL);
        return *value_;
    }

private:
    static void init(){
        value_ = new T();
        if (!detail::has_no_destroy<T>::value){
            // atexit(func) 用于注册一个在程序正常终止时自动调用的函数 func
            ::atexit(destroy);
        }
    }

    static void destroy(){
        typedef char T_must_be_complete_type[sizeof(T) == 0 ? -1 : 1];
        T_must_be_complete_type dummy; (void) dummy;

        delete value_;
        value_ = NULL;
    }

    /*          pthread_once(&ponce_, init);
    首次调用时, init 会被执行，同时 ponce_ 被标记为"已完成"
    后续任何线程再次调用 pthread_once 且传入同一个 ponce_ 时, 
    函数会直接返回, init_routine 不会再次执行           */
    static pthread_once_t ponce_;
    static T*             value_;
};

template<typename T>
pthread_once_t Singleton<T>::ponce_ = PTHREAD_ONCE_INIT;

template<typename T>
T* Singleton<T>::value_ = NULL;

}   // namespace muduo

#endif  // MUDUO_BASE_SINGLETON_H