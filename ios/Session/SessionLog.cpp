// SPDX-License-Identifier: GPL-3.0-or-later
#include "SessionLog.hpp"
#include <cstdio>
#include <ctime>
#include <sys/stat.h>
namespace flatheadset {
SessionLog& SessionLog::shared(){static SessionLog log;return log;}
void SessionLog::open(const std::string& path,std::size_t limit){std::lock_guard<std::mutex> lock(mutex_);path_=path;limit_=limit;kept_=false;}
bool SessionLog::kept() const {std::lock_guard<std::mutex> lock(mutex_);return kept_;}
std::string SessionLog::previous(const std::string& path) {
    const auto dot=path.rfind('.'),slash=path.rfind('/');
    const bool extension=dot!=std::string::npos && dot>0 && (slash==std::string::npos || dot>slash+1);
    return extension?path.substr(0,dot)+".previous"+path.substr(dot):path+".previous";
}
bool SessionLog::write(const std::string& line) {
    std::lock_guard<std::mutex> lock(mutex_);
    if(path_.empty())return false;
    struct stat info{};
    if(limit_ && stat(path_.c_str(),&info)==0 && static_cast<std::size_t>(info.st_size)>=limit_)std::rename(path_.c_str(),previous(path_).c_str());
    std::FILE* file=std::fopen(path_.c_str(),"a");
    if(!file)return kept_=false;
    char stamp[32];const std::time_t now=std::time(nullptr);std::tm utc{};gmtime_r(&now,&utc);
    std::strftime(stamp,sizeof(stamp),"%Y-%m-%dT%H:%M:%SZ",&utc);
    std::string text=line;for(char& c:text)if(c=='\n' || c=='\r')c=' ';
    const bool written=std::fprintf(file,"%s %s\n",stamp,text.c_str())>0;
    return kept_=(std::fclose(file)==0 && written);
}
}
