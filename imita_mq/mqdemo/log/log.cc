#include<ctime>
#include<iostream>

// ==========================================
// 1. ANSI 颜色终端控制码
// ==========================================
#define COLOR_RESET  "\033[0m"    // 恢复终端默认颜色
#define COLOR_GRAY   "\033[90m"   // 灰色 (Debug)
#define COLOR_GREEN  "\033[32m"   // 绿色 (Info)
#define COLOR_RED    "\033[31m"   // 红色 (Error)


#define DEBUG_LEVEL 0
#define INFO_LEVEL 1
#define ERROR_LEVEL 2
#define DEFAULT_LEVEL DEBUG_LEVEL

// ==========================================
// 3. 核心底座：带颜色的万能 LOG 宏
// ==========================================
#define LOG(color, level_desc, level, format, ...) do { \
    if (level >= DEFAULT_LEVEL) { \
        time_t t = time(nullptr); \
        struct tm* ptm = localtime(&t); \
        char time_str[32]; \
        strftime(time_str, 31, "%H:%M:%S", ptm); \
        /* 把 color 宏和 COLOR_RESET 宏直接拼接到字符串字面量的首尾 */ \
        printf(color "[%s][%s]   [%s:%d] " format COLOR_RESET "\n", \
               level_desc, time_str, __FILE__, __LINE__, ##__VA_ARGS__); \
    } \
} while(0) 

// ==========================================
// 4. 业务层调用的便捷宏 (注入对应颜色)
// ==========================================
#define DLOG(format, ...) LOG(COLOR_GRAY,  "Debug", DEBUG_LEVEL, format, ##__VA_ARGS__)
#define ILOG(format, ...) LOG(COLOR_GREEN, "Info",  INFO_LEVEL,  format, ##__VA_ARGS__)
#define ELOG(format, ...) LOG(COLOR_RED,   "Error", ERROR_LEVEL, format, ##__VA_ARGS__)


int main()
{
    ILOG("xzq");
    DLOG("xzq2");
    ELOG("Xzq3");
    return 0;            
}
