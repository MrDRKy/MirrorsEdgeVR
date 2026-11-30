#include "harness.hpp"
#include "../host/diagnostic_snapshot.hpp"
#include "../core/vr_menu.hpp"
#include <chrono>
#include <fstream>
#include <iterator>
#include <thread>
namespace {
namespace fs=std::filesystem;
struct DiagnosticFixture {
    fs::path base=fs::weakly_canonical(fs::temp_directory_path());
    fs::path dir=base/("mevr_diag_fixture_"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    DiagnosticFixture() { fs::create_directory(dir); }
    ~DiagnosticFixture() {
        // Удаляем только собственную непосредственную временную папку.
        if(dir.parent_path()==base && dir.filename().string().rfind("mevr_diag_fixture_",0)==0) {
            std::error_code ec; fs::remove_all(dir,ec);
        }
    }
    void Put(const std::string& name,const std::string& text) { std::ofstream o(dir/name,std::ios::binary); o<<text; }
    static std::string Read(const fs::path& path) { std::ifstream f(path,std::ios::binary); return {std::istreambuf_iterator<char>(f),{}}; }
    void Originals() { Put("mevr.log","game\n"); Put("mevr_host.log","host\n"); Put("params_live.txt","squeezeR = 0.1\n"); Put("menu_host.txt","host.fps = 72\n"); }
};
}
TEST(diagnostics_snapshot_copies_selected_files_and_newest_session_without_mutation) {
    DiagnosticFixture f; f.Originals(); f.Put("session_20261017_100000_001_1_000000.csv","old");
    f.Put("session_20261017_100000_001_1_000001.csv","new\n"); f.Put("secret.txt","unrelated");
    const auto older=f.dir/"session_20261017_100000_001_1_000000.csv", newer=f.dir/"session_20261017_100000_001_1_000001.csv";
    fs::last_write_time(older,fs::file_time_type::clock::now()-std::chrono::seconds(3));
    auto r=mevr::CaptureDiagnostics(f.dir,"run_A");
    CHECK(r.saved && !r.partial && r.entries.size()==5);
    CHECK(DiagnosticFixture::Read(r.directory/"mevr.log")=="game\n");
    CHECK(DiagnosticFixture::Read(r.directory/newer.filename())=="new\n");
    CHECK(!fs::exists(r.directory/older.filename()) && !fs::exists(r.directory/"secret.txt"));
    CHECK(DiagnosticFixture::Read(newer)=="new\n" && DiagnosticFixture::Read(older)=="old");
    CHECK(fs::exists(r.directory/"manifest.tsv"));
}
TEST(diagnostics_snapshot_records_missing_and_limits_bytes) {
    DiagnosticFixture f; f.Put("mevr.log","0123456789"); f.Put("mevr_host.log","abcdefghij");
    auto r=mevr::CaptureDiagnostics(f.dir,"limited",4,6);
    CHECK(r.saved && r.partial);
    CHECK(DiagnosticFixture::Read(r.directory/"mevr.log")=="0123");
    CHECK(DiagnosticFixture::Read(r.directory/"mevr_host.log")=="ab");
    CHECK(DiagnosticFixture::Read(f.dir/"mevr.log")=="0123456789");
    const auto manifest=DiagnosticFixture::Read(r.directory/"manifest.tsv");
    CHECK(manifest.find("truncated")!=std::string::npos && manifest.find("missing")!=std::string::npos);
}
TEST(diagnostics_snapshot_never_overwrites_or_accepts_path_names) {
    DiagnosticFixture f; f.Originals();
    auto first=mevr::CaptureDiagnostics(f.dir,"same");
    CHECK(first.saved);
    f.Put("mevr.log","changed"); auto second=mevr::CaptureDiagnostics(f.dir,"same");
    CHECK(!second.saved && !second.error.empty());
    CHECK(DiagnosticFixture::Read(first.directory/"mevr.log")=="game\n");
    for(const char* bad:{"","../escape","a/b","a\\b","a.b","a\tb"}) {
        auto out=mevr::CaptureDiagnostics(f.dir,bad); CHECK(!out.saved && !out.error.empty());
    }
    CHECK(!mevr::CaptureDiagnostics(f.dir,"zero",0,1).saved);
    CHECK(!mevr::CaptureDiagnostics(f.dir/"absent","run").saved);
}
TEST(diagnostics_snapshot_empty_source_reports_incomplete_instead_of_success) {
    DiagnosticFixture f; auto r=mevr::CaptureDiagnostics(f.dir,"empty");
    CHECK(!r.saved && r.partial && !r.error.empty());
    CHECK(fs::exists(r.directory/"manifest.tsv"));
}
TEST(menu_diagnostic_action_is_exposed_and_does_not_serialize_params) {
    auto m=mevr::VrMenu::Default(); int count=0;
    for(size_t t=0;t<m.tabs.size();++t) for(size_t n=0;n<m.tabs[t].items.size();++n) {
        const auto& item=m.tabs[t].items[n]; if(item.action!="save_diagnostics") continue;
        CHECK(item.kind==mevr::MenuKind::Button && item.enabled);
        auto e=m.Click({static_cast<int>(t),static_cast<int>(n),0});
        CHECK(e.kind==mevr::MenuEvent::Action && e.action=="save_diagnostics"); ++count;
    }
    CHECK(count==1 && m.SerializeParams().empty());
}
TEST(diagnostics_worker_owns_one_request_and_polls_without_blocking) {
    DiagnosticFixture f; f.Originals(); mevr::DiagnosticWorker worker;
    const bool started=worker.Request(f.dir,"worker"); CHECK(started); if(!started) return;
    CHECK(worker.Busy()); CHECK(!worker.Request(f.dir,"duplicate"));
    CHECK(!worker.Poll(nullptr) && worker.Busy());
    mevr::DiagnosticResult result; bool done=false;
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
    while(!done && std::chrono::steady_clock::now()<deadline) { done=worker.Poll(&result); if(!done) std::this_thread::yield(); }
    CHECK(done && result.saved && !worker.Busy());
    CHECK(!fs::exists(f.dir/"diagnostics/duplicate"));
    CHECK(!worker.Poll(&result));
}
TEST(diagnostics_snapshot_refuses_nonregular_inputs_and_output_parent) {
    DiagnosticFixture f; f.Originals();
    fs::remove(f.dir/"params_live.txt"); fs::create_directory(f.dir/"params_live.txt");
    const auto r=mevr::CaptureDiagnostics(f.dir,"nonregular");
    CHECK(r.saved && r.partial && !fs::exists(r.directory/"params_live.txt"));
    DiagnosticFixture blocked; blocked.Put("diagnostics","foreign");
    CHECK(!mevr::CaptureDiagnostics(blocked.dir,"run").saved);
    CHECK(DiagnosticFixture::Read(blocked.dir/"diagnostics")=="foreign");
}
TEST(diagnostics_snapshot_does_not_follow_source_symlinks_when_supported) {
    DiagnosticFixture f; f.Originals(); fs::remove(f.dir/"mevr.log"); f.Put("foreign.txt","foreign");
    std::error_code ec; fs::create_symlink(f.dir/"foreign.txt",f.dir/"mevr.log",ec);
    if(ec) { std::printf("SKIP diagnostic symlink fixture: %s\n",ec.message().c_str()); return; }
    const auto r=mevr::CaptureDiagnostics(f.dir,"link");
    CHECK(r.saved && r.partial && !fs::exists(r.directory/"mevr.log"));
    CHECK(DiagnosticFixture::Read(f.dir/"foreign.txt")=="foreign");
}
