#ifndef __M_LOG_H__
#define __M_LOG_H__

#include<iostream>
#include<ctime>
#define DEBUG_LEVEL 0
#define INFO_LEVEL 1
#define ERROR_LEVEL 2

#define DEFALUT_LEVEL DEBUG_LEVEL

#define LOG(level_desc,level,format,...) do { \
    if(level >= DEBUG_LEVEL){ \
        time_t t = time(nullptr);\
        struct tm* tmp = localtime(&t);\
        char time_str[32];\
        strftime(time_str,31,"%H:%M:%S",tmp);\
        printf("[%s][%s]  [%s:%d]\t" format "\n",level_desc,time_str,__FILE__,__LINE__,##__VA_ARGS__);\
    }\
}while(0)

#define DLOG(format,...) LOG("DEBUG",DEBUG_LEVEL,format,##__VA_ARGS__)
#define ILOG(format,...) LOG("INFO",INFO_LEVEL,format,##__VA_ARGS__)
#define ELOG(format,...) LOG("ERROR",ERROR_LEVEL,format,##__VA_ARGS__)


#endif


