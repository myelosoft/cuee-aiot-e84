#pragma once
#include <stddef.h>
#include <stdint.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <sys/time.h>
static inline int lwip_socket(int a,int b,int c){(void)a;(void)b;(void)c;return -1;}
static inline int lwip_close(int s){(void)s;return 0;}
static inline int lwip_setsockopt(int s,int l,int o,const void*v,socklen_t n){return 0;}
static inline int lwip_sendto(int s,const void*d,size_t n,int f,const struct sockaddr*a,socklen_t l){return -1;}
static inline int lwip_recv(int s,void*d,size_t n,int f){return -1;}
#define lwip_htons(x) htons(x)
