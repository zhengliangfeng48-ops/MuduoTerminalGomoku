// endian: 字节序
#ifndef MUDUO_NET_ENDIAN_H
#define MUDUO_NET_ENDIAN_H

#include <stdint.h>
#include <endian.h>

namespace muduo{

namespace net{

namespace sockets{

// the inline assembler code makes type blur,
// so we disable warnings for a while.

// 将当前所有的警告设置“压栈”保存起来
#pragma GCC diagnostic push
// 忽略 -Wconversion 警告. 该警告会在代码中存在可能改变值的隐式类型转换时触发
#pragma GCC diagnostic ignored "-Wconversion"
// 忽略 -Wold-style-cast 警告. 该警告针对使用 C 风格强制转换(如 (int)someVar )的情况
#pragma GCC diagnostic ignored "-Wold-style-cast"

// h: host(主机字节序); be: big-endian(大端字节序)
inline uint64_t hostToNetwork64(uint64_t host64){
    return htobe64(host64);
}

inline uint32_t hostToNetwork32(uint32_t host32){
    return htobe32(host32);
}

inline uint16_t hostToNetwork16(uint16_t host16){
    return htobe16(host16);
}

inline uint64_t networkToHost64(uint64_t net64){
    return be64toh(net64);
}

inline uint32_t networkToHost32(uint32_t net32){
    return be32toh(net32);
}

inline uint16_t networkToHost16(uint16_t net16){
    return be16toh(net16);
}

// 会把之前 push 保存的警告设置恢复回来
#pragma GCC diagnostic pop

}   // namespace sockets
}   // namespace net
}   // namespace muduo

#endif  // MUDUO_NET_ENDIAN_H