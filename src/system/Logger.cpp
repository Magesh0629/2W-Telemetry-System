#include "Logger.h"
#include <stdarg.h>
namespace pts { namespace { void log(const char* level,const char* tag,const char* fmt,va_list args){ char b[192]; vsnprintf(b,sizeof(b),fmt,args); Serial.printf("[%10lu] %-5s %-8s %s\n",(unsigned long)millis(),level,tag,b); } }
void Logger::begin(uint32_t baud){ Serial.begin(baud); }
void Logger::info(const char*t,const char*f,...){va_list a;va_start(a,f);log("INFO",t,f,a);va_end(a);} void Logger::warning(const char*t,const char*f,...){va_list a;va_start(a,f);log("WARN",t,f,a);va_end(a);} void Logger::error(const char*t,const char*f,...){va_list a;va_start(a,f);log("ERROR",t,f,a);va_end(a);} void Logger::debug(const char*t,const char*f,...){va_list a;va_start(a,f);log("DEBUG",t,f,a);va_end(a);} }
