#pragma once
// Воспроизведение записанной сессии (session_*.csv) вместо шлема: режим --sim --replay <файл> [--replay-from <с>].
// Подаёт играм те же позы/стики/кнопки/импульсы прыжка, что получала игра при записи; старт по файлу replay.go.
#include "../core/session_record.hpp"
#include "../core/vr_view.hpp"
#include <fstream>
#include <string>
#include <vector>
namespace mevr {
struct RawReplayFrame {
    float stick[2]{};
    float run = 0;
    uint32_t jumps = 0;
    bool active = false;
    Pose head;
    Pose hands[2];

    void ApplyHands(const Pose& anchor, Pose (&out)[2]) const {
        if (!active) return;
        const float yaw = HeadYawXr(anchor.q) - HeadYawXr(head.q);
        const Quat turn = FromAxisAngle({0, 1, 0}, yaw);
        for (int hand = 0; hand < 2; ++hand) {
            out[hand].p = anchor.p + Rotate(turn, hands[hand].p - head.p);
            out[hand].q = Normalize(Mul(turn, hands[hand].q));
        }
    }
};

class ReplayInput {
public:
    bool LoadRaw(const std::string& path) {
        std::ifstream file(path, std::ios::binary);
        std::string line;
        if (!std::getline(file, line)) return false;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (SessionSchemaFromHeader(line) != 3) return false;
        std::vector<SessionRow> clip;
        while (std::getline(file, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            SessionRow row;
            if (file.eof() || line.size() > 16384 || !DecodeSessionRow(line, row, 3) ||
                !row.pose_time.known || !row.input.head_tracked || !row.input.hands_tracked ||
                !row.gestures || !row.input.gameplay || row.input.menu || row.input.cutscene)
                return false;
            if (!clip.empty() && (row.t_ms < clip.back().t_ms ||
                row.t_ms - clip.front().t_ms > 30000 || row.reset ||
                row.input.origin_gen != clip.front().input.origin_gen ||
                row.pose_time.ns <= clip.back().pose_time.ns ||
                row.pose_time.ns - clip.back().pose_time.ns > 100000000)) return false;
            for (float axis : row.input.stick)
                if (!std::isfinite(axis) || std::abs(axis) > 1) return false;
            for (const auto* pose : {&row.input.head, &row.input.hand[0], &row.input.hand[1]}) {
                const auto& p = pose->p;
                const auto& q = pose->q;
                for (float value : {p.x, p.y, p.z, q.x, q.y, q.z, q.w})
                    if (!std::isfinite(value)) return false;
            }
            if (clip.size() == 4096) return false;
            clip.push_back(row);
        }
        if (file.bad() || clip.size() < 2) return false;
        rows_ = std::move(clip);
        idx_ = 0;
        started_ = rawFinished_ = false;
        rawFrame_ = {};
        rawReplay_ = {};
        return true;
    }

    RawReplayFrame StepRaw(bool go, bool ready, uint64_t now, uint32_t scripted) {
        if (rows_.empty() || rawFinished_ || (!started_ && !(go && ready))) return rawFrame_;
        if (!started_) { started_ = true; t0_ = rawLastTick_ = now; }
        const uint64_t elapsed = now - t0_;
        if (!go || !ready || now - rawLastTick_ > 100 || idx_ == rows_.size()) {
            rawFinished_ = true;
            const auto jumps = rawFrame_.jumps;
            rawFrame_ = {};
            rawFrame_.jumps = jumps;
            return rawFrame_;
        }
        rawLastTick_ = now;
        while (idx_ < rows_.size() && rows_[idx_].t_ms - rows_.front().t_ms <= elapsed) {
            auto row = rows_[idx_++];
            row.scripted = scripted;
            const auto output = rawReplay_.Apply(row);
            rawFrame_.stick[0] = row.input.stick[0];
            rawFrame_.stick[1] = row.input.stick[1];
            rawFrame_.run = output.run_intensity;
            rawFrame_.active = true;
            rawFrame_.head = row.input.head;
            rawFrame_.hands[0] = row.input.hand[0];
            rawFrame_.hands[1] = row.input.hand[1];
            if (output.jump) ++rawFrame_.jumps;
        }
        return rawFrame_;
    }

    bool Load(const std::string& path, double fromSec = 0) {
        rows_.clear(); idx_ = 0; started_ = false;
        std::ifstream f(path, std::ios::binary); if (!f) return false;
        std::string line; std::getline(f, line);   // заголовок
        uint64_t first = 0; bool have = false;
        while (std::getline(f, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            SessionRow r; if (!DecodeSessionRow(line, r)) continue;
            if (!have) { first = r.t_ms; have = true; }
            if (r.t_ms < first + (uint64_t)(fromSec * 1000.0)) continue;
            if (!rows_.empty() && r.t_ms < rows_.back().t_ms) continue;   // время идёт только вперёд
            rows_.push_back(r);
        }
        return !rows_.empty();
    }
    bool Active() const { return !rows_.empty(); }
    size_t Size() const { return rows_.size(); }
    // go — разрешение на старт (файл replay.go); nowMs — часы хоста. nullptr, пока не стартовали или запись кончилась.
    const SessionRow* At(bool go, uint64_t nowMs) {
        if (rows_.empty() || (!started_ && !go)) return nullptr;
        if (!started_) { started_ = true; t0_ = nowMs; }
        const uint64_t el = nowMs - t0_, base = rows_.front().t_ms;
        while (idx_ + 1 < rows_.size() && rows_[idx_ + 1].t_ms - base <= el) ++idx_;
        if (rows_.back().t_ms - base + 500 < el) return nullptr;   // запись кончилась
        return &rows_[idx_];
    }
    double Progress() const { return rows_.empty() ? 0 : (double)idx_ / (double)rows_.size(); }
private:
    std::vector<SessionRow> rows_; size_t idx_ = 0; bool started_ = false; uint64_t t0_ = 0;
    SessionReplay rawReplay_;
    RawReplayFrame rawFrame_;
    bool rawFinished_ = false;
    uint64_t rawLastTick_ = 0;
};
}  // namespace mevr
