#include "../src/stability.h"
#include <cassert>
#include <iostream>
#include <map>
#include <set>
#include <string>

using namespace stability;
struct Files {
    std::map<std::string,std::string> data;
    std::set<int> failOperations;
    int operations = 0;
    bool Exists(const std::string& p) const { return data.count(p) != 0; }
    bool Move(const std::string& a, const std::string& b) {
        if (failOperations.count(++operations) || !Exists(a)) return false;
        data[b] = data.at(a); data.erase(a); return true;
    }
    bool Drop(const std::string& a) {
        if (failOperations.count(++operations)) return false;
        data.erase(a); return true;
    }
    auto Transaction() {
        auto exists = [this](const std::string& a) { return Exists(a); };
        auto move = [this](const std::string& a, const std::string& b) { return Move(a,b); };
        auto drop = [this](const std::string& a) { return Drop(a); };
        return FileSwap<std::string,decltype(exists),decltype(move),decltype(drop)>(exists,move,drop);
    }
};
static Files Original() {
    Files f;
    f.data = {{"app","app-v1"},{"app.new","app-v2"},{"config","user-settings"},{"config.new","merged-settings"},
              {"menu","old-shortcut"},{"menu.new","new-shortcut"},{"alt-menu","other-language"},{"unrelated","keep-me"},
              {"new-file.new","fresh"}};
    return f;
}
static bool Stage(auto& tx) {
    return tx.Replace("app","app.new","app.old") && tx.Replace("config","config.new","config.old") &&
           tx.Replace("menu","menu.new","menu.old") && tx.Remove("alt-menu","alt-menu.old") &&
           tx.Replace("new-file","new-file.new","new-file.old");
}
static void CheckOld(const Files& f) {
    assert(f.data.at("app") == "app-v1" && f.data.at("config") == "user-settings");
    assert(f.data.at("menu") == "old-shortcut" && f.data.at("alt-menu") == "other-language");
    assert(f.data.at("unrelated") == "keep-me" && !f.Exists("new-file"));
    for (auto& [name,val] : f.data) assert(!name.ends_with(".old"));
}
int main() {
    // bounded frame collection, ten million events, no unbounded vector growth
    std::vector<int> samples;
    for (int i = 0; i < 10000000; ++i) Sample(samples, i);
    assert(samples.size() == kSessionSamples && samples.front() == 0 && samples.back() == kSessionSamples - 1);
    assert(!Sample(samples, 99));
    std::vector<std::string> archived;
    for (int i = 0; i < 1000; ++i) Sample(archived, std::to_string(i), kArchivedSessions);
    assert(archived.size() == kArchivedSessions);
    // restart delays cap at 8 seconds and reset only on recovery
    Retry retry; double now = 1000;
    assert(retry.Due(now));
    for (int i = 0; i < 20; ++i) {
        retry.Failure(now); const double expected = now + 500.0 * (1u << std::min(i,4));
        assert(retry.next == expected && !retry.Due(expected - 1) && retry.Due(expected));
        now = expected;
    }
    retry.Success(); assert(retry.Due(0));
    // capture memory estimate: large HDR footprints; overflow/dimension guards
    CaptureBudget sdr(512), hdr(512), unlimited(0), small(1);
    int n = 0; while (sdr.Reserve(1920,1080,false)) ++n;
    assert(n >= 10 && n <= 12 && sdr.used <= sdr.bytes);
    n = 0; while (hdr.Reserve(3840,2160,true)) ++n;
    assert(n == 1 && hdr.used <= hdr.bytes);
    assert(!small.Reserve(1920,1080,false) && small.used == 0);
    assert(!unlimited.Reserve(0,100,true) && !unlimited.Reserve(20000,20000,true));
    for (int i=0;i<40;++i) assert(unlimited.Reserve(3840,2160,true));
    // latency policy keeps active cards unchanged and never slows the inactive desktop below that rate
    for (int active : {0, 16, 33, 100, 500}) for (int inactive : {0, 50, 200, 1000}) {
        assert(CaptureInterval(active, inactive, true) == active);
        assert(CaptureInterval(active, inactive, false) == std::max(active, inactive));
    }
    assert(IdlePoll(4.0)==8 && IdlePoll(8.3)==8 && IdlePoll(16.67)==16 && IdlePoll(100)==16);
    assert(TrimDeadline(1000,0)==-1 && TrimDeadline(1000,60)==61000 && TrimDeadline(5000,10)==15000);
    assert(!unlimited.Reserve(INT64_MAX,INT64_MAX,true) && !unlimited.Reserve(INT64_MIN,1,false));
    // Simulate the actual foreground scheduler with continuously changing windows.
    // The fixed-order version only copied the first two; every window now progresses
    // within ceil(visible/budget) passes without exceeding the copy budget.
    for (size_t count : {1, 2, 3, 10, 40, 80}) for (size_t budget : {1, 2, 4, 99}) {
        FairCursor cursor; std::vector<unsigned> served(count);
        const size_t passes = (count + budget - 1) / budget;
        for (size_t pass = 0; pass < passes; ++pass) {
            const size_t copied = cursor.Visit(count, budget, [&](size_t i) { ++served.at(i); return true; });
            assert(copied <= budget);
        }
        for (auto n : served) assert(n > 0);
    }
    // A duplicated card does not consume the unique texture budget repeatedly.
    { FairCursor cursor; std::vector<int> cards{0, 0, 1, 1, 2, 2, 3, 3};
      std::set<int> all;
      for (int pass = 0; pass < 4; ++pass) {
          std::set<int> copied;
          assert(cursor.Visit(cards.size(), 2, [&](size_t i) { return copied.insert(cards.at(i)).second; }) == 2);
          all.insert(copied.begin(), copied.end());
      }
      assert(all.size() == 4);
      assert(cursor.Visit(0, 2, [](size_t) { assert(false); return true; }) == 0);
      assert(cursor.Visit(1, 0, [](size_t) { assert(false); return true; }) == 0);
      assert(cursor.Visit(1, 2, [](size_t i) { assert(i == 0); return true; }) == 1);
    }
    // Output mode alone must not determine UI brightness. A 32-bit
    // SDR duplication texture remains SDR even on an HDR display.
    { const auto sdr = CaptureColor(false,false,true,false,2.5f);
      const auto hdr8 = CaptureColor(true,false,true,false,2.5f);
      const auto hdr16 = CaptureColor(true,true,false,false,2.5f);
      const auto force16 = CaptureColor(false,true,false,true,2.5f);
      assert(sdr.valid && !sdr.hdr && sdr.white==1);
      assert(hdr8.valid && !hdr8.hdr && hdr8.white==1);
      assert(hdr16.valid && hdr16.hdr && hdr16.white==2.5f);
      assert(force16.valid && !force16.hdr && force16.gammaTest && force16.white==1);
      assert(!CaptureColor(false,true,false,false,2.5f).valid);
      assert(!CaptureColor(true,false,false,false,2.5f).valid);
      assert(!CaptureColor(true,true,true,false,2.5f).valid);
      assert(CaptureColor(true,true,false,false,0).white==1);
      assert(CaptureColor(true,true,false,false,INFINITY).white==1);
      assert(CaptureColor(true,true,false,false,NAN).white==1);
    }
    // normal success: backups remain until Finish, even after all file changes
    { auto f = Original(); auto tx = f.Transaction(); assert(Stage(tx));
      assert(f.data.at("app") == "app-v2" && f.data.at("app.old") == "app-v1");
      assert(!f.Exists("alt-menu") && f.Exists("alt-menu.old"));
      assert(tx.Finish() && !f.Exists("app.old") && !f.Exists("alt-menu.old"));
      assert(f.data.at("unrelated") == "keep-me"); }
    // every file-stage failure restores the old executable, settings and shortcut, and removes fresh files
    for (int operation = 1; operation <= 8; ++operation) {
        auto f=Original(); auto tx=f.Transaction(); f.failOperations.insert(operation);
        assert(!Stage(tx)); assert(tx.Rollback()); CheckOld(f);
    }
    // late system-registration failure: file backups have not yet been discarded
    { auto f=Original(); auto tx=f.Transaction(); assert(Stage(tx)); assert(tx.Rollback()); CheckOld(f); }
    // missing staged payload must not silently count as replacement
    { auto f=Original(); f.data.erase("app.new"); auto tx=f.Transaction(); assert(!Stage(tx)); assert(tx.Rollback()); CheckOld(f); }
    // interruption leaves a recovery copy: do not overwrite it
    { auto f=Original(); f.data["app.old"]="earlier-recovery"; auto tx=f.Transaction(); assert(!Stage(tx)); assert(tx.Rollback());
      assert(f.data.at("app.old")=="earlier-recovery" && f.data.at("app")=="app-v1"); }
    // if a rollback move itself fails, preserve its backup and continue other rollbacks
    { auto f=Original(); auto tx=f.Transaction(); assert(Stage(tx)); f.failOperations.insert(f.operations+2);
      assert(!tx.Rollback()); assert(f.data.at("app")=="app-v1"); assert(f.data.at("alt-menu.old")=="other-language"); }
    std::cout << "PASS: bounded statistics, restart backoff, capture budgeting, idle/refresh policies, fair capture scheduling, output color policy, all 8 injected file failures, late rollback, stale backup and rollback-failure preservation.\n";
}
