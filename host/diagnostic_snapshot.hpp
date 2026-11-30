#pragma once
#include <filesystem>
#include <string>
#include <vector>
#include <fstream>
#include <algorithm>
#include <array>
#include <future>
#include <chrono>
namespace mevr {
struct DiagnosticEntry { std::string name, status; uintmax_t bytes = 0, sourceBytes = 0; };
struct DiagnosticResult {
    bool saved = false, partial = false;
    std::filesystem::path directory;
    std::vector<DiagnosticEntry> entries;
    std::string error;
};
inline DiagnosticResult CaptureDiagnostics(const std::filesystem::path& root, const std::string& name,
                                           uintmax_t perFile = 32u*1024u*1024u, uintmax_t total = 64u*1024u*1024u) {
    namespace fs = std::filesystem;
    DiagnosticResult r;
    if (name.empty() || name.size()>80 || name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=std::string::npos || !perFile || !total) {
        r.error="invalid name/limits"; return r;
    }
    std::error_code ec;
    if (!fs::is_directory(root,ec) || ec) { r.error="source directory unavailable"; return r; }
    const auto parent=root/"diagnostics";
    const auto status=fs::symlink_status(parent,ec);
    if (ec==std::errc::no_such_file_or_directory) ec.clear();
    if (ec || (status.type()!=fs::file_type::not_found && status.type()!=fs::file_type::directory)) {
        r.error="diagnostics directory is not a regular directory"; return r;
    }
    fs::create_directory(parent,ec);
    if(ec) { r.error="cannot create diagnostics directory"; return r; }
    r.directory=parent/name;
    if(!fs::create_directory(r.directory,ec) || ec) { r.error="snapshot name occupied or unavailable"; return r; }

    std::vector<fs::path> sources;
    for(const char* file:{"mevr.log","mevr_host.log","params_live.txt","menu_host.txt"}) sources.push_back(root/file);
    fs::path newest; fs::file_time_type newestTime{}; bool metadataFailed=false;
    for(fs::directory_iterator it(root,ec),end;!ec && it!=end;it.increment(ec)) {
        const auto file=it->path().filename().string();
        if(file.size()<=12 || file.rfind("session_",0)!=0 || file.substr(file.size()-4)!=".csv") continue;
        const auto middle=file.substr(8,file.size()-12);
        if(middle.empty() || middle.find_first_not_of("0123456789_")!=std::string::npos) continue;
        std::error_code itemError;
        const auto sourceType=it->symlink_status(itemError).type();
        if(itemError) { metadataFailed=true; continue; }
        if(sourceType!=fs::file_type::regular) continue;
        const auto time=it->last_write_time(itemError); if(itemError) { metadataFailed=true; continue; }
        if(newest.empty() || time>newestTime || (time==newestTime && file>newest.filename().string())) {
            newest=it->path(); newestTime=time;
        }
    }
    const bool listFailed=bool(ec); ec.clear();
    if(listFailed || metadataFailed) {
        r.entries.push_back({"session_scan",listFailed ? "list_error" : "metadata_error",0,0}); r.partial=true;
    }
    if(!newest.empty()) sources.push_back(newest);
    else { r.entries.push_back({"session_*.csv",listFailed ? "list_error" : "missing",0,0}); r.partial=true; }
    size_t copied=0; uintmax_t remaining=total;
    for(const auto& source:sources) {
        DiagnosticEntry entry; entry.name=source.filename().string();
        const auto st=fs::symlink_status(source,ec);
        if(ec==std::errc::no_such_file_or_directory || st.type()==fs::file_type::not_found) {
            entry.status="missing"; ec.clear();
        } else if(ec || st.type()!=fs::file_type::regular) {
            entry.status="not_regular"; ec.clear();
        } else {
            entry.sourceBytes=fs::file_size(source,ec);
            const auto beforeTime=fs::last_write_time(source,ec);
            if(ec) { entry.status="stat_error"; ec.clear(); }
            else {
                const uintmax_t wanted=std::min(entry.sourceBytes,std::min(perFile,remaining));
                std::ifstream input(source,std::ios::binary);
                std::ofstream output(r.directory/source.filename(),std::ios::binary|std::ios::out);
                if(!input || !output) entry.status="open_error";
                else {
                    std::array<char,16384> buffer{};
                    while(entry.bytes<wanted) {
                        const auto amount=static_cast<std::streamsize>(std::min<uintmax_t>(buffer.size(),wanted-entry.bytes));
                        input.read(buffer.data(),amount); const auto got=input.gcount();
                        if(got>0) { output.write(buffer.data(),got); if(!output) break; entry.bytes+=static_cast<uintmax_t>(got); }
                        if(got!=amount) break;
                    }
                    output.flush(); bool ok=bool(output); output.close(); ok=ok && !output.fail();
                    if(!ok || input.bad()) entry.status="copy_error";
                    else if(entry.bytes!=wanted) entry.status="source_shrank";
                    else { entry.status=wanted<entry.sourceBytes ? "truncated" : "copied"; ++copied; }
                    std::error_code sizeError,timeError;
                    const auto afterSize=fs::file_size(source,sizeError);
                    const auto afterTime=fs::last_write_time(source,timeError);
                    if(sizeError || timeError || afterSize!=entry.sourceBytes || afterTime!=beforeTime) entry.status+="_changed";
                    remaining-=entry.bytes;
                }
            }
        }
        if(entry.status!="copied") r.partial=true;
        r.entries.push_back(entry);
    }
    std::ofstream manifest(r.directory/"manifest.tsv",std::ios::binary|std::ios::out);
    manifest<<"# best_effort_live_snapshot; not an atomic multi-file capture\nfile\tstatus\tbytes\tsource_bytes\n";
    for(const auto& entry:r.entries) manifest<<entry.name<<'\t'<<entry.status<<'\t'<<entry.bytes<<'\t'<<entry.sourceBytes<<'\n';
    manifest.flush(); const bool written=bool(manifest); manifest.close();
    r.saved=written && !manifest.fail() && copied>0;
    if(!r.saved) r.error=copied ? "manifest write failed" : "no source files copied";
    return r;
}
class DiagnosticWorker {
public:
    bool Request(const std::filesystem::path& root,const std::string& name) {
        if(Busy()) return false;
        try { job_=std::async(std::launch::async,[root,name]{return CaptureDiagnostics(root,name);}); return true; }
        catch(const std::exception&) { return false; }
    }
    bool Busy() const { return job_.valid(); }
    bool Poll(DiagnosticResult* output) {
        if(!output || !Busy() || job_.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return false;
        try { *output=job_.get(); }
        catch(const std::exception& e) { *output={}; output->error=e.what(); }
        return true;
    }
private:
    std::future<DiagnosticResult> job_;
};
}
