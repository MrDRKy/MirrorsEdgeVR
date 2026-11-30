#pragma once
#include "../core/session_record.hpp"
#include <filesystem>
#include <fstream>
#include <algorithm>
namespace mevr {
class SessionRecorder {
    static bool OwnedName(const std::string& name){
        if(name.rfind("session_",0)!=0||name.size()<4||name.substr(name.size()-4)!=".csv")return false;
        const auto tail=name.substr(8,name.size()-12);std::vector<std::string> fields;size_t start=0;
        for(;;){auto end=tail.find('_',start);fields.push_back(tail.substr(start,end==std::string::npos?end:end-start));if(end==std::string::npos)break;start=end+1;}
        if(fields.size()!=5||fields[0].size()!=8||fields[1].size()!=6||fields[2].size()!=3||fields[3].empty()||fields[4].size()<6)return false;
        for(const auto& s:fields)if(s.empty()||s.find_first_not_of("0123456789")!=std::string::npos)return false;return true;
    }
    std::filesystem::path dir_,path_;std::string stem_;std::ofstream stream_;
    size_t limit_=0,keep_=0,bytes_=0,rows_=0,part_=0;bool ready_=false;
    bool Fail(const char* message){error=message;ready_=false;stream_.close();return false;}
    bool Open(){
        namespace fs=std::filesystem;std::error_code ec;
        for(;;){
            std::ostringstream p;p<<stem_<<'_'<<std::setw(6)<<std::setfill('0')<<part_++<<".csv";path_=dir_/p.str();
            const auto status=fs::symlink_status(path_,ec);
            if(ec==std::errc::no_such_file_or_directory)ec.clear();
            if(ec)return Fail("session: cannot check output name");
            if(status.type()==fs::file_type::not_found)break; // dangling links are occupied too
        }
        stream_.open(path_,std::ios::binary|std::ios::out);if(!stream_)return Fail("session: cannot open output");
        const std::string header=SessionHeader()+"\n";stream_<<header;bytes_=header.size();rows_=0;
        std::vector<fs::path> files;
        for(fs::directory_iterator it(dir_,ec),end;!ec&&it!=end;it.increment(ec)){
            const auto& p=it->path();const auto name=p.filename().u8string();
            if(!it->is_symlink(ec)&&it->is_regular_file(ec)&&OwnedName(name)){
                std::ifstream old(p,std::ios::binary);std::string header;std::getline(old,header);
                if(p==path_||header==SessionHeader())files.push_back(p);
            }
        }
        if(ec)return Fail("session: cannot list rotation directory");
        std::sort(files.begin(),files.end());
        size_t remove=files.size()>keep_?files.size()-keep_:0;
        for(const auto& p:files)if(remove&&p!=path_){if(!fs::remove(p,ec)||ec)return Fail("session: cannot rotate old output");--remove;}
        if(!stream_)return Fail("session: header write failed");return true;
    }
public:
    bool Init(const std::filesystem::path& dir,const std::string& stem,size_t limit=16*1024*1024,size_t keep=8){
        Close();error.clear();
        if(!OwnedName(stem+"_000000.csv")||!keep||limit<=SessionHeader().size()+1)return Fail("session: invalid limits/name");
        std::error_code ec;std::filesystem::create_directories(dir,ec);if(ec)return Fail("session: cannot create directory");
        dir_=dir;stem_=stem;limit_=limit;keep_=keep;part_=0;ready_=true;return true;
    }
    bool Write(const SessionRow& row){
        if(!ready_)return false;const std::string line=EncodeSessionRow(row)+"\n";
        if(SessionHeader().size()+1+line.size()>limit_)return Fail("session: row exceeds file limit");
        if(!stream_.is_open()||bytes_+line.size()>limit_){if(stream_.is_open()){stream_.flush();if(!stream_)return Fail("session: flush failed");stream_.close();}if(!Open())return false;}
        stream_<<line;bytes_+=line.size();if(++rows_%72==0)stream_.flush();if(!stream_)return Fail("session: row write failed");return true;
    }
    bool Close(){
        ready_=false;if(!stream_.is_open())return error.empty();
        stream_.flush();const bool flushed=bool(stream_);stream_.close();
        if(!flushed||stream_.fail()){error="session: final flush/close failed";return false;}return true;
    }
    std::string error;
};
}
