#include "muduo/net/SocketsOps.h"

#include "muduo/base/Logging.h"
#include "muduo/base/Types.h"
#include "muduo/net/Endian.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>  // snprintf
#include <sys/socket.h>
#include <sys/uio.h>  // readv
#include <unistd.h>

using namespace muduo;
using namespace muduo::net;

namespace{

typedef struct sockaddr SA;

// 用于兼容 Valgrind 内存检测工具和不支持 accept4 系统调用的老旧系统或内核
#if VALGRIND || defined (NO_ACCEPT4)
void setNonBlockAndCloseOnExec(int sockfd){
    // non-block
    // F_GETFL: 获取打开文件描述的状态标志
    int flags = ::fcntl(sockfd, F_GETFL, 0);
    flags |= O_NONBLOCK;
    // F_SETFL: 修改打开文件描述的状态标志
    int ret = ::fcntl(sockfd, F_SETFL, flags);
    // FIXME check

    // close-on-exec
    /* F_GETFD & F_SETFD 用于操作文件描述符标志
       描述符标志仅属于单个文件描述符, 而状态标志由多个副本
       (如通过 dup 或 fork 产生的) 共享                 */
    flags = ::fcntl(sockfd, F_GETFD, 0);
    /* 若设置该位 FD_CLOEXEC, 当进程调用 execve 成功加载新程序时，
       该文件描述符会被自动关闭                             */
    flags |= FD_CLOEXEC;
    ret = ::fcntl(sockfd, F_SETFD, flags);
    // FIXME check

    (void)ret;
}
#endif

}   // namespace 

// static_cast 只有三条合法路径: 同类型, void* 往返, 基类/派生类
// 故以下的 5 个转换函数都需要先隐式转换为 void* 
const struct sockaddr* sockets::sockaddr_cast(const struct sockaddr_in6* addr){
    return static_cast<const struct sockaddr*>(implicit_cast<const void*>(addr));
}

struct sockaddr* sockets::sockaddr_cast(struct sockaddr_in6* addr){
    return static_cast<struct sockaddr*>(implicit_cast<void*>(addr));
}

const struct sockaddr* sockets::sockaddr_cast(const struct sockaddr_in* addr){
    return static_cast<const struct sockaddr*>(implicit_cast<const void*>(addr));
}

const struct sockaddr_in* sockets::sockaddr_in_cast(const struct sockaddr* addr){
    return static_cast<const struct sockaddr_in*>(implicit_cast<const void*>(addr));
}

const struct sockaddr_in6* sockets::sockaddr_in6_cast(const struct sockaddr* addr){
    return static_cast<const struct sockaddr_in6*>(implicit_cast<const void*>(addr));
}

int sockets::createNonblockingOrDie(sa_family_t family){
#if VALGRIND
    int sockfd = ::socket(family, SOCK_STREAM, IPPROTO_TCP);
    if (sockfd < 0){
        LOG_SYSFATAL << "sockets::createNonblockingOrDie";
    }

    setNonBlockAndCloseOnExec(sockfd);
#else
    int sockfd = ::socket(family, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, IPPROTO_TCP);
    if (sockfd < 0){
        LOG_SYSFATAL << "sockets::createNonblockingOrDie";
    }
#endif
    return sockfd;
}

void sockets::bindOrDie(int sockfd, const struct sockaddr* addr){
    int ret = ::bind(sockfd, addr, static_cast<socklen_t>(sizeof(struct sockaddr_in6)));
    if (ret < 0){
        LOG_SYSFATAL << "sockets::bindOrDie";
    }
}

void sockets::listenOrDie(int sockfd){
    // SOMAXCONN默认值: Linux 5.4 为 128, 5.4 及之后为 4096
    int ret = ::listen(sockfd, SOMAXCONN);
    if (ret < 0){
        LOG_SYSFATAL << "sockets::listenOrDie";
    }
}

int sockets::accept(int sockfd, struct sockaddr_in6* addr){
    socklen_t addrlen = static_cast<socklen_t>(sizeof *addr);
#if VALGRIND || defined (NO_ACCEPT4)
    int connfd = ::accept(sockfd, sockaddr_cast(addr), &addrlen);
    setNonBlockAndCloseOnExec(connfd);
#else
    // 在 accepting 新连接的同时，原子性地设置文件描述符的标志位
    int connfd = ::accept4(sockfd, sockaddr_cast(addr),
                            &addrlen, SOCK_NONBLOCK | SOCK_CLOEXEC);
#endif
    if (connfd < 0){
        int savedErrno = errno;
        LOG_SYSERR << "Socket::accept";
        switch (savedErrno){
        case EAGAIN:        // 套接字被标记为非阻塞, 且当前没有待处理的连接
        case ECONNABORTED:  // 一个连接在建立过程中被中止
        case EINTR:         // 在有效连接到达之前, 系统调用被捕获的信号中断了
        case EPROTO:        // 协议错误     // ???
        case EPERM:         // 防火墙规则禁止了此连接
        case EMFILE:        // 已达到进程级别的打开文件描述符数量上限
            // per-process lmit of open file desctiptor ???
            // expected errors
            errno = savedErrno;
            break;
        case EBADF:         // sockfd 不是一个有效的、已打开的文件描述符
        case EFAULT:        // addr 参数指向的地址不在用户进程可写的内存空间内
        case EINVAL:        // 套接字没有处于监听状态, 或者 addrlen 参数无效 (例如为负数)
        case ENFILE:        // 已达到系统级别的打开文件总数上限
        case ENOBUFS:       // 没有足够的内存可用, 
        case ENOMEM:        //      这通常意味着套接字缓冲区受限，而非系统内存耗尽
        case ENOTSOCK:      // 文件描述符 sockfd 指向的是一个普通文件, 而不是套接字
        case EOPNOTSUPP:    // 引用的套接字类型不支持 accept 操作
            // unexpected errors
            LOG_FATAL << "unexpected error of ::accept " << savedErrno;
            break;
        default:
            LOG_FATAL << "unknown error of ::accept " << savedErrno;
            break;
        }
    }
    return connfd;
}

int sockets::connect(int sockfd, const struct sockaddr* addr){
    return ::connect(sockfd, addr, static_cast<socklen_t>(sizeof(struct sockaddr_in6)));
}

ssize_t sockets::read(int sockfd, void *buf, size_t count){
    return ::read(sockfd, buf, count);
}

ssize_t sockets::readv(int sockfd, const struct iovec *iov, int iovcnt){
    return ::readv(sockfd, iov, iovcnt);
}

ssize_t sockets::write(int sockfd, const void *buf, size_t count){
    return ::write(sockfd, buf, count);
}

void sockets::close(int sockfd){
    if (::close(sockfd) < 0){
        LOG_SYSERR << "sockets::close";
    }
}

void sockets::shutdownWrite(int sockfd){
    if (::shutdown(sockfd, SHUT_WR) < 0){   // 失败 return -1 & errno
        LOG_SYSERR << "sockets::shutdownWrite";
    }
}

void sockets::toIpPort(char* buf, size_t size,
                       const struct sockaddr* addr){
    if (addr->sa_family == AF_INET6){
        buf[0] = '[';
        toIp(buf+1, size-1, addr);
        size_t end = ::strlen(buf);
        const struct sockaddr_in6* addr6 = sockaddr_in6_cast(addr);
        uint16_t port = sockets::networkToHost16(addr6->sin6_port);
        assert(size > end);
        snprintf(buf+end, size-end, "]:%u", port);
        return;
    }
    toIp(buf, size, addr);
    size_t end = ::strlen(buf);
    const struct sockaddr_in* addr4 = sockaddr_in_cast(addr);
    uint16_t port = sockets::networkToHost16(addr4->sin_port);
    assert(size > end);
    snprintf(buf+end, size-end, ":%u", port);
}

void sockets::toIp(char* buf, size_t size,
                   const struct sockaddr* addr){
    if (addr->sa_family == AF_INET){
        assert(size >= INET_ADDRSTRLEN);
        const struct sockaddr_in* addr4 = sockaddr_in_cast(addr);
        ::inet_ntop(AF_INET, &addr4->sin_addr, buf, static_cast<socklen_t>(size));
    }else if (addr->sa_family == AF_INET6){
        assert(size >= INET6_ADDRSTRLEN);
        const struct sockaddr_in6* addr6 = sockaddr_in6_cast(addr);
        ::inet_ntop(AF_INET6, &addr6->sin6_addr, buf, static_cast<socklen_t>(size));
    }
}

void sockets::fromIpPort(const char* ip, uint16_t port,
                         struct sockaddr_in* addr){
    addr->sin_family = AF_INET;
    addr->sin_port = hostToNetwork16(port);
    // 成功 1, 异常 0, 失败 -1
    if (::inet_pton(AF_INET, ip, &addr->sin_addr) <= 0){
        LOG_SYSERR << "sockets::fromIpPort";
    }
}

void sockets::fromIpPort(const char* ip, uint16_t port,
                         struct sockaddr_in6* addr){
    addr->sin6_family = AF_INET6;
    addr->sin6_port = hostToNetwork16(port);
    if (::inet_pton(AF_INET6, ip, &addr->sin6_addr) <= 0){
        LOG_SYSERR << "sockets::fromIpPort";
    }
}

int sockets::getSocketError(int sockfd){
    int optval;
    socklen_t optlen = static_cast<socklen_t>(sizeof optval);

    /*  ::getsockopt 获取套接字选项的当前值, 成功 0, 失败 -1 & errno
    int getsockopt(int sockfd, int level, int optname,
                   void *optval, socklen_t *optlen);
    optlen: 调用前必须传入缓冲区大小, 函数返回后它会变为实际写入的字节数    */
    if (::getsockopt(sockfd, SOL_SOCKET, SO_ERROR, &optval, &optlen) < 0){
        return errno;
    }else{
        // 等于 0 则无 error, 否则 errno 即为 optval
        return optval;
    }
}

// getsockname / getpeername 用于获取一个已绑定套接字的 本地/对端 地址, 
// 成功 0, 失败 -1 & errno
struct sockaddr_in6 sockets::getLocalAddr(int sockfd){
    struct sockaddr_in6 localaddr;
    memZero(&localaddr, sizeof localaddr);
    socklen_t addrlen = static_cast<socklen_t>(sizeof localaddr);
    if (::getsockname(sockfd, sockaddr_cast(&localaddr), &addrlen) < 0){
        LOG_SYSERR << "sockets::getLocalAddr";
    }
    return localaddr;
}

struct sockaddr_in6 sockets::getPeerAddr(int sockfd){
    struct sockaddr_in6 peeraddr;
    memZero(&peeraddr, sizeof peeraddr);
    socklen_t addrlen = static_cast<socklen_t>(sizeof peeraddr);
    if (::getpeername(sockfd, sockaddr_cast(&peeraddr), &addrlen) < 0){
        LOG_SYSERR << "sockets::getPeerAddr";
    }
    return peeraddr;
}

bool sockets::isSelfConnect(int sockfd){
    struct sockaddr_in6 localaddr = getLocalAddr(sockfd);
    struct sockaddr_in6 peeraddr = getPeerAddr(sockfd);
    if (localaddr.sin6_family == AF_INET){
        const struct sockaddr_in* laddr4 = reinterpret_cast<struct sockaddr_in*>(&localaddr);
        const struct sockaddr_in* raddr4 = reinterpret_cast<struct sockaddr_in*>(&peeraddr);
        return laddr4->sin_port == raddr4->sin_port
            && laddr4->sin_addr.s_addr == raddr4->sin_addr.s_addr;
    }else if (localaddr.sin6_family == AF_INET6){
        return localaddr.sin6_port == peeraddr.sin6_port
            && memcmp(&localaddr.sin6_addr, &peeraddr.sin6_addr, sizeof localaddr.sin6_addr) == 0;
    }else{
        return false;
    }
}
