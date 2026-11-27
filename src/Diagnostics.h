#pragma once

// Long-run stability diagnostics (header-only).
//
// Every REPORT_INTERVAL_SEC seconds one row is appended to
//   bin/data/diagnostics/diag_<start time>.csv   (flushed immediately, survives a crash)
// and a one-line "[Diag]" summary is logged. Periodic system and heap snapshots
// can be enabled below; stall captures run independently of that setting.
//
// What it answers:
//   * Are ofVideoPlayer / VideoSlot objects accumulating?  (live_* vs expected_*)
//   * Is the main loop slow, or only the video decoders?   (fps vs vid_fps_per_slot)
//   * Which phase is slow: update, load, destroy, draw, Syphon publish, GPU?
//   * Is any process resource growing: footprint, threads, mach ports, fds?

#include "ofMain.h"

#include <atomic>
#include <array>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <map>
#include <sstream>
#include <thread>
#include <string>
#include <utility>
#include <vector>

#include <libproc.h>
#include <mach/mach.h>
#include <mach_debug/ipc_info.h>
#include <sys/resource.h>
#include <sys/sysctl.h>
#include <unistd.h>

namespace Diag {

constexpr double REPORT_INTERVAL_SEC = 60.0;
constexpr bool ENABLE_PERIODIC_SNAPSHOTS = false;
constexpr double SNAPSHOT_INTERVAL_SEC = 1800.0;
constexpr double FIRST_SNAPSHOT_SEC = 120.0;
constexpr double PORT_SPACE_INTERVAL_SEC = 24.0 * 60.0 * 60.0;
constexpr double PORT_EVENT_INTERVAL_SEC = 15.0 * 60.0;
constexpr double PORT_EVENT_WARMUP_SEC = 60.0;
constexpr double PORT_EVENT_FOLLOWUP_SEC = 60.0;
constexpr double HITCH_LOG_MS = 250.0;
constexpr int MAX_HITCH_LOGS_PER_INTERVAL = 20;
constexpr double SLOW_LOAD_LOG_MS = 1000.0;
// Watchdog: if the main loop doesn't start a new frame for this long, capture a stack
// sample of the stuck process plus system state.
constexpr double STALL_CAPTURE_AFTER_MS = 2000.0;

using Clock = std::chrono::steady_clock;
inline double msSince(Clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
}

// Counts live instances of T-tagged objects, including copies and moved-from objects
// (which still run a destructor).
template <class Tag>
struct LiveCounter {
    static inline std::atomic<long long> live{0};
    static inline std::atomic<long long> created{0};
    static inline std::atomic<long long> destroyed{0};
    LiveCounter() noexcept { ++live; ++created; }
    LiveCounter(const LiveCounter&) noexcept { ++live; ++created; }
    LiveCounter(LiveCounter&&) noexcept { ++live; ++created; }
    LiveCounter& operator=(const LiveCounter&) noexcept { return *this; }
    LiveCounter& operator=(LiveCounter&&) noexcept { return *this; }
    ~LiveCounter() { --live; ++destroyed; }
};

struct PlayerTag {};
struct SlotTag {};

// Drop-in ofVideoPlayer that is counted.
class TrackedVideoPlayer : public ofVideoPlayer {
    LiveCounter<PlayerTag> counter_;
};

struct ProcStats {
    double footprintMB = 0, residentMB = 0, virtualMB = 0, internalMB = 0, compressedMB = 0;
    int threads = -1, machPorts = -1, fds = -1;
    double cpuSec = 0;
    long long inblock = 0, oublock = 0, majflt = 0, minflt = 0;
    double sysWiredMB = 0, sysCompressorMB = 0, sysFreeMB = 0, swapUsedMB = 0;
    long long swapouts = 0, pageouts = 0;
    int pressureLevel = -1;
};

inline ProcStats readProcStats() {
    ProcStats s;
    const double MB = 1024.0 * 1024.0;

    task_vm_info_data_t vi;
    mach_msg_type_number_t viCount = TASK_VM_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&vi, &viCount) == KERN_SUCCESS) {
        s.footprintMB = vi.phys_footprint / MB;
        s.residentMB = vi.resident_size / MB;
        s.virtualMB = vi.virtual_size / MB;
        s.internalMB = vi.internal / MB;
        s.compressedMB = vi.compressed / MB;
    }

    thread_act_array_t threads = nullptr;
    mach_msg_type_number_t nThreads = 0;
    if (task_threads(mach_task_self(), &threads, &nThreads) == KERN_SUCCESS) {
        s.threads = (int)nThreads;
        for (mach_msg_type_number_t i = 0; i < nThreads; ++i)
            mach_port_deallocate(mach_task_self(), threads[i]);
        vm_deallocate(mach_task_self(), (vm_address_t)threads, nThreads * sizeof(thread_t));
    }

    mach_port_name_array_t names = nullptr;
    mach_port_type_array_t types = nullptr;
    mach_msg_type_number_t nNames = 0, nTypes = 0;
    if (mach_port_names(mach_task_self(), &names, &nNames, &types, &nTypes) == KERN_SUCCESS) {
        s.machPorts = (int)nNames;
        vm_deallocate(mach_task_self(), (vm_address_t)names, nNames * sizeof(*names));
        vm_deallocate(mach_task_self(), (vm_address_t)types, nTypes * sizeof(*types));
    }

    int fdBytes = proc_pidinfo(getpid(), PROC_PIDLISTFDS, 0, nullptr, 0);
    if (fdBytes > 0) s.fds = fdBytes / (int)sizeof(proc_fdinfo);

    struct rusage ru;
    if (getrusage(RUSAGE_SELF, &ru) == 0) {
        s.cpuSec = ru.ru_utime.tv_sec + ru.ru_utime.tv_usec * 1e-6
                 + ru.ru_stime.tv_sec + ru.ru_stime.tv_usec * 1e-6;
        s.inblock = ru.ru_inblock;
        s.oublock = ru.ru_oublock;
        s.majflt = ru.ru_majflt;
        s.minflt = ru.ru_minflt;
    }

    vm_statistics64_data_t vs;
    mach_msg_type_number_t vsCount = HOST_VM_INFO64_COUNT;
    const host_t host = mach_host_self();
    const kern_return_t hostResult = host_statistics64(host, HOST_VM_INFO64, (host_info64_t)&vs, &vsCount);
    const kern_return_t releaseResult = mach_port_deallocate(mach_task_self(), host);
    if (releaseResult != KERN_SUCCESS)
        ofLogError("Diag") << "Could not release host port: " << mach_error_string(releaseResult);
    if (hostResult == KERN_SUCCESS) {
        const double page = (double)vm_page_size;
        s.sysWiredMB = vs.wire_count * page / MB;
        s.sysCompressorMB = vs.compressor_page_count * page / MB;
        s.sysFreeMB = vs.free_count * page / MB;
        s.swapouts = (long long)vs.swapouts;
        s.pageouts = (long long)vs.pageouts;
    } else {
        ofLogError("Diag") << "host_statistics64 failed: " << mach_error_string(hostResult);
    }

    xsw_usage swap;
    size_t swapLen = sizeof(swap);
    if (sysctlbyname("vm.swapusage", &swap, &swapLen, nullptr, 0) == 0)
        s.swapUsedMB = swap.xsu_used / MB;

    int level = 0;
    size_t levelLen = sizeof(level);
    if (sysctlbyname("kern.memorystatus_vm_pressure_level", &level, &levelLen, nullptr, 0) == 0)
        s.pressureLevel = level;

    return s;
}

// Time spent in the current frame, by phase (ms).
struct FrameTimes {
    double update = 0, renderer = 0, load = 0, destroy = 0, audio = 0;
    double draw = 0, publish = 0, gpuFinish = 0;
};

struct Stat {
    double sum = 0, max = 0;
    long long n = 0;
    void add(double v) { sum += v; if (v > max) max = v; ++n; }
    double avg() const { return n ? sum / n : 0.0; }
};

// Counts sampled from the renderer at report time.
struct RendererCounts {
    int slots = 0, nextSlots = 0, pendingSlots = 0;
    int loadedCurrent = 0, loadedNext = 0, loadedPending = 0;
};

struct AudioCounts {
    int liveEngines = 0;
    long long loadCalls = 0;
    long long enginesCreated = 0;
    long long enginesReleased = 0;
    long long sourceBufferBytes = 0;
    long long retainedBufferBytes = 0;
};

enum class PortEventKind { VideoLoad, VideoClose, SlotDestroy, AudioStop, AudioStart, Count };
using PortIdentity = std::pair<mach_port_name_t, natural_t>;
using PortEntries = std::map<PortIdentity, mach_port_type_t>;

struct PortEvent {
    PortEventKind kind = PortEventKind::VideoLoad;
    unsigned long long id = 0;
    PortEntries before;
};

class Monitor {
public:
    ~Monitor() {
        watchdogStop_ = true;
        if (watchdog_.joinable()) watchdog_.join();
    }

    // ---- per-frame hooks -------------------------------------------------
    void beginUpdate() {
        auto now = Clock::now();
        if (started_) {
            double dt = std::chrono::duration<double, std::milli>(now - lastFrameStart_).count();
            finishFrame(dt);
        } else {
            started_ = true;
            startTime_ = now;
            lastReport_ = now;
            lastSnapshot_ = now;
            openFiles();
            prevProc_ = readProcStats();
            nextPortSpaceSnapshotSec_ = PORT_SPACE_INTERVAL_SEC;
            capturePortSpace("startup", 0.0);
            lastBeatMs_ = nowMs();
            watchdog_ = std::thread([this] { watchdogLoop(); });
        }
        lastFrameStart_ = now;
        lastBeatMs_ = nowMs();
        cur_ = FrameTimes{};
        checkPortEventFollowups(now);
    }

    FrameTimes& cur() { return cur_; }
    bool sampleGpuNow() const { return (totalFrames_ % 120) == 0; }

    // ---- event hooks -----------------------------------------------------
    void noteLoad(double ms, bool ok, const std::string& path) {
        cur_.load += ms;
        loads_.add(ms);
        ++totalLoads_;
        if (!ok) ++loadFails_;
        if (ms >= SLOW_LOAD_LOG_MS)
            ofLogWarning("Diag") << "SLOW LOAD " << (int)ms << " ms (" << (ok ? "ok" : "FAILED") << "): "
                                 << ofFile(path).getFileName();
    }
    void noteClose(double ms) {
        cur_.destroy += ms;
        closes_.add(ms);
        ++totalCloses_;
    }
    void noteVideoUpdate(double ms, bool currentPlayer, bool loaded, bool frameNew,
                         const std::string& path) {
        videoUpdates_.add(ms);
        if (currentPlayer) currentVideoUpdates_.add(ms);
        else preloadedVideoUpdates_.add(ms);
        if (loaded) ++videoLoadedUpdateCount_;
        if (frameNew) ++videoNewFrameCount_;
        if (ms >= SLOW_LOAD_LOG_MS)
            ofLogWarning("Diag") << "SLOW VIDEO UPDATE " << (int)ms << " ms ("
                << (currentPlayer ? "current" : "preloaded") << ", loaded=" << loaded
                << "): " << ofFile(path).getFileName();
    }
    void noteDestroy(double ms, int count) {
        cur_.destroy += ms;
        destroys_.add(ms);
        destroyedSlots_ += count;
        if (ms >= SLOW_LOAD_LOG_MS)
            ofLogWarning("Diag") << "SLOW DESTROY " << (int)ms << " ms for " << count << " slots";
    }
    void noteAudioLoad(double ms) { cur_.audio += ms; audioLoads_.add(ms); }
    void noteVideoFrame(int playingSlots, int newFrames) {
        vidNewFrames_ += newFrames;
        playingSlotFrames_ += playingSlots;
    }
    void noteTransition() { ++transitions_; }
    void notePreloadStall() { ++preloadStalls_; }

    PortEvent beginPortEvent(PortEventKind kind) {
        PortEvent event;
        event.kind = kind;
        if (!started_) return event;
        const auto now = Clock::now();
        const auto index = static_cast<size_t>(kind);
        if (std::chrono::duration<double>(now - startTime_).count() < PORT_EVENT_WARMUP_SEC ||
            (portEventSampled_[index] &&
             std::chrono::duration<double>(now - lastPortEvent_[index]).count() < PORT_EVENT_INTERVAL_SEC))
            return event;
        portEventSampled_[index] = true;
        lastPortEvent_[index] = now;
        double readMs = 0;
        if (!readPortEntries(event.before, readMs)) return event;
        event.id = ++portEventId_;
        writePortEvent(event.id, kind, "before", event.before, {}, readMs, "n/a");
        return event;
    }

    void endPortEvent(PortEvent event, const char* outcome = "n/a") {
        if (!event.id) return;
        PortEntries after;
        double readMs = 0;
        if (!readPortEntries(after, readMs)) return;
        PortEntries added, removed;
        for (const auto& entry : after)
            if (!event.before.count(entry.first)) added.insert(entry);
        for (const auto& entry : event.before)
            if (!after.count(entry.first)) removed.insert(entry);
        writePortEvent(event.id, event.kind, "after", after, added, readMs, outcome);
        writePortEvent(event.id, event.kind, "removed", after, removed, readMs, outcome);
        PendingPortEvent pending;
        pending.id = event.id;
        pending.kind = event.kind;
        pending.due = Clock::now() + std::chrono::duration_cast<Clock::duration>(
            std::chrono::duration<double>(PORT_EVENT_FOLLOWUP_SEC));
        pending.added = std::move(added);
        pending.before = std::move(event.before);
        pending.after = std::move(after);
        pendingPortEvents_.push_back(std::move(pending));
    }

    // ---- reporting -------------------------------------------------------
    bool reportDue() const {
        return started_ && std::chrono::duration<double>(Clock::now() - lastReport_).count() >= REPORT_INTERVAL_SEC;
    }

    void report(const RendererCounts& rc, const AudioCounts& ac) {
        auto now = Clock::now();
        const double wall = std::chrono::duration<double>(now - lastReport_).count();
        const double uptime = std::chrono::duration<double>(now - startTime_).count();
        lastReport_ = now;

        ProcStats ps = readProcStats();
        const double cpuPct = wall > 0 ? 100.0 * (ps.cpuSec - prevProc_.cpuSec) / wall : 0.0;

        const long long livePlayers = LiveCounter<PlayerTag>::live;
        const long long liveSlots = LiveCounter<SlotTag>::live;
        const long long expectedSlots = rc.slots + rc.nextSlots + rc.pendingSlots;
        const long long expectedPlayers = expectedSlots * 2;
        const double playingSlotSec = playingSlotFrames_ > 0 && frames_.n > 0
            ? playingSlotFrames_ * (frameDt_.avg() / 1000.0) : 0.0;
        const double vidFpsPerSlot = playingSlotSec > 0 ? vidNewFrames_ / playingSlotSec : 0.0;
        const double idleAvg = frameDt_.avg() - updates_.avg() - draws_.avg();

        Row r;
        r.add("timestamp", ofGetTimestampString("%Y-%m-%d %H:%M:%S"));
        r.add("uptime_h", uptime / 3600.0, 3);
        r.add("frames", frameDt_.n);
        r.add("fps", frameDt_.avg() > 0 ? 1000.0 / frameDt_.avg() : 0.0, 1);
        r.add("dt_max_ms", frameDt_.max, 1);
        r.add("hitch_50", hitch50_);
        r.add("hitch_100", hitch100_);
        r.add("hitch_250", hitch250_);
        r.add("hitch_1000", hitch1000_);
        r.add("update_avg_ms", updates_.avg(), 2);
        r.add("update_max_ms", updates_.max, 1);
        r.add("renderer_avg_ms", renderers_.avg(), 2);
        r.add("renderer_max_ms", renderers_.max, 1);
        r.add("draw_avg_ms", draws_.avg(), 2);
        r.add("draw_max_ms", draws_.max, 1);
        r.add("publish_avg_ms", publishes_.avg(), 2);
        r.add("publish_max_ms", publishes_.max, 1);
        r.add("gpu_finish_avg_ms", gpuFinish_.avg(), 2);
        r.add("gpu_finish_max_ms", gpuFinish_.max, 1);
        r.add("idle_avg_ms", idleAvg, 2);
        r.add("vid_fps_per_slot", vidFpsPerSlot, 1);
        r.add("vid_new_frames", vidNewFrames_);
        r.add("loads", loads_.n);
        r.add("load_fails", loadFails_);
        r.add("load_avg_ms", loads_.avg(), 1);
        r.add("load_max_ms", loads_.max, 1);
        r.add("closes", closes_.n);
        r.add("close_avg_ms", closes_.avg(), 2);
        r.add("close_max_ms", closes_.max, 1);
        r.add("video_update_avg_ms", videoUpdates_.avg(), 2);
        r.add("video_update_max_ms", videoUpdates_.max, 1);
        r.add("current_video_update_max_ms", currentVideoUpdates_.max, 1);
        r.add("preloaded_video_update_max_ms", preloadedVideoUpdates_.max, 1);
        r.add("video_loaded_updates", videoLoadedUpdateCount_);
        r.add("video_new_frames", videoNewFrameCount_);
        r.add("destroyed_slots", destroyedSlots_);
        r.add("destroy_max_ms", destroys_.max, 1);
        r.add("audio_loads", audioLoads_.n);
        r.add("audio_load_max_ms", audioLoads_.max, 1);
        r.add("audio_engines_live", ac.liveEngines);
        r.add("audio_load_calls_total", ac.loadCalls);
        r.add("audio_engines_created_total", ac.enginesCreated);
        r.add("audio_engines_released_total", ac.enginesReleased);
        r.add("audio_source_buffer_mb", ac.sourceBufferBytes / (1024.0 * 1024.0), 2);
        r.add("audio_retained_buffer_mb", ac.retainedBufferBytes / (1024.0 * 1024.0), 2);
        r.add("transitions", transitions_);
        r.add("preload_stalls", preloadStalls_);
        r.add("slots", rc.slots);
        r.add("next_slots", rc.nextSlots);
        r.add("pending_slots", rc.pendingSlots);
        r.add("loaded_current", rc.loadedCurrent);
        r.add("loaded_next", rc.loadedNext);
        r.add("loaded_pending", rc.loadedPending);
        r.add("live_slots", liveSlots);
        r.add("expected_slots", expectedSlots);
        r.add("live_players", livePlayers);
        r.add("expected_players", expectedPlayers);
        r.add("total_players_created", LiveCounter<PlayerTag>::created.load());
        r.add("total_players_destroyed", LiveCounter<PlayerTag>::destroyed.load());
        r.add("total_loads", totalLoads_);
        r.add("total_closes", totalCloses_);
        r.add("footprint_mb", ps.footprintMB, 1);
        r.add("resident_mb", ps.residentMB, 1);
        r.add("internal_mb", ps.internalMB, 1);
        r.add("compressed_mb", ps.compressedMB, 1);
        r.add("virtual_mb", ps.virtualMB, 0);
        r.add("threads", ps.threads);
        r.add("mach_ports", ps.machPorts);
        r.add("fds", ps.fds);
        r.add("cpu_pct", cpuPct, 1);
        r.add("proc_inblock", ps.inblock - prevProc_.inblock);
        r.add("proc_oublock", ps.oublock - prevProc_.oublock);
        r.add("proc_majflt", ps.majflt - prevProc_.majflt);
        r.add("sys_wired_mb", ps.sysWiredMB, 0);
        r.add("sys_compressor_mb", ps.sysCompressorMB, 0);
        r.add("sys_free_mb", ps.sysFreeMB, 0);
        r.add("swap_used_mb", ps.swapUsedMB, 0);
        r.add("swapouts", ps.swapouts - prevProc_.swapouts);
        r.add("pageouts", ps.pageouts - prevProc_.pageouts);
        r.add("mem_pressure", ps.pressureLevel);
        writeCsv(r);

        ofLogNotice("Diag") << "up=" << std::fixed << std::setprecision(2) << uptime / 3600.0 << "h"
            << " fps=" << std::setprecision(1) << (frameDt_.avg() > 0 ? 1000.0 / frameDt_.avg() : 0.0)
            << " dtMax=" << (int)frameDt_.max << "ms"
            << " hitch>100ms=" << hitch100_
            << " vidFps/slot=" << vidFpsPerSlot
            << " loadAvg/max=" << (int)loads_.avg() << "/" << (int)loads_.max << "ms"
            << " videoUpdateMax=" << (int)videoUpdates_.max << "ms"
            << " closeMax=" << (int)closes_.max << "ms"
            << " | players live=" << livePlayers << " expected=" << expectedPlayers
            << " loaded=" << (rc.loadedCurrent + rc.loadedNext + rc.loadedPending)
            << " slots live=" << liveSlots << " expected=" << expectedSlots
            << " | footprint=" << (int)ps.footprintMB << "MB threads=" << ps.threads
            << " ports=" << ps.machPorts << " fds=" << ps.fds;

        if (livePlayers != expectedPlayers || liveSlots != expectedSlots)
            ofLogWarning("Diag") << "OBJECT COUNT MISMATCH: live players=" << livePlayers
                << " (expected " << expectedPlayers << "), live slots=" << liveSlots
                << " (expected " << expectedSlots << ") - something is holding on to players";

        prevProc_ = ps;
        resetInterval();

        if (uptime >= nextPortSpaceSnapshotSec_) {
            const auto day = static_cast<unsigned long long>(uptime / PORT_SPACE_INTERVAL_SEC);
            capturePortSpace("day_" + std::to_string(day), uptime);
            nextPortSpaceSnapshotSec_ = (day + 1) * PORT_SPACE_INTERVAL_SEC;
        }

        const double sinceSnap = std::chrono::duration<double>(now - lastSnapshot_).count();
        const double nextSnap = snapshotCount_ == 0 ? FIRST_SNAPSHOT_SEC : SNAPSHOT_INTERVAL_SEC;
        if (ENABLE_PERIODIC_SNAPSHOTS &&
            (sinceSnap >= nextSnap - 1.0 || (snapshotCount_ == 0 && uptime >= FIRST_SNAPSHOT_SEC))) {
            takeSnapshot();
            lastSnapshot_ = now;
        }
    }

private:
    struct PendingPortEvent {
        unsigned long long id = 0;
        PortEventKind kind = PortEventKind::VideoLoad;
        Clock::time_point due;
        PortEntries added;
        PortEntries before;
        PortEntries after;
    };

    static const char* portEventName(PortEventKind kind) {
        switch (kind) {
            case PortEventKind::VideoLoad: return "video_load";
            case PortEventKind::VideoClose: return "video_close";
            case PortEventKind::SlotDestroy: return "slot_destroy";
            case PortEventKind::AudioStop: return "audio_stop";
            case PortEventKind::AudioStart: return "audio_load_play";
            case PortEventKind::Count: break;
        }
        return "invalid";
    }

    bool readPortEntries(PortEntries& entries, double& elapsedMs) {
        const auto start = Clock::now();
        ipc_info_space_t space{};
        ipc_info_name_array_t names = nullptr;
        ipc_info_tree_name_array_t tree = nullptr;
        mach_msg_type_number_t nameCount = 0, treeCount = 0;
        const kern_return_t result = mach_port_space_info(
            mach_task_self(), &space, &names, &nameCount, &tree, &treeCount);
        if (result == KERN_SUCCESS) {
            for (mach_msg_type_number_t i = 0; i < nameCount; ++i) {
                if (names[i].iin_type != MACH_PORT_TYPE_NONE)
                    entries.emplace(PortIdentity{names[i].iin_name, names[i].iin_object}, names[i].iin_type);
            }
        } else {
            ofLogError("Diag") << "Event mach_port_space_info failed: " << mach_error_string(result);
        }
        if (names) vm_deallocate(mach_task_self(), (vm_address_t)names, nameCount * sizeof(*names));
        if (tree) vm_deallocate(mach_task_self(), (vm_address_t)tree, treeCount * sizeof(*tree));
        elapsedMs = msSince(start);
        return result == KERN_SUCCESS;
    }

    void writePortEvent(unsigned long long id, PortEventKind kind, const char* phase,
                        const PortEntries& entries, const PortEntries& selected,
                        double readMs, const char* outcome) {
        const std::string path = dir_ + "/portevents_" + stamp_ + ".txt";
        std::ofstream out(path, std::ios::app);
        if (!out) {
            ofLogError("Diag") << "Could not write Mach port event log: " << path;
            return;
        }
        size_t receiveCount = 0;
        for (const auto& entry : entries)
            if (entry.second & MACH_PORT_TYPE_RECEIVE) ++receiveCount;
        out << "timestamp=" << ofGetTimestampString("%Y-%m-%dT%H:%M:%S")
            << " uptime_seconds=" << std::fixed << std::setprecision(3)
            << std::chrono::duration<double>(Clock::now() - startTime_).count()
            << " event=" << id << " kind=" << portEventName(kind) << " phase=" << phase
            << " outcome=" << outcome << " named=" << entries.size() << " receive=" << receiveCount
            << " snapshot_ms=" << readMs << " selected=" << selected.size() << " entries=";
        for (const auto& entry : selected)
            out << "0x" << std::hex << entry.first.first << "/0x" << entry.first.second
                << "/0x" << entry.second << std::dec << ";";
        out << "\n";
        out.flush();
        if (!out) ofLogError("Diag") << "Error writing Mach port event log: " << path;
    }

    void checkPortEventFollowups(Clock::time_point now) {
        for (auto it = pendingPortEvents_.begin(); it != pendingPortEvents_.end();) {
            if (now < it->due) { ++it; continue; }
            PortEntries current, surviving, delayed;
            double readMs = 0;
            if (readPortEntries(current, readMs)) {
                for (const auto& entry : it->added) {
                    const auto found = current.find(entry.first);
                    if (found != current.end()) surviving.insert(*found);
                }
                for (const auto& entry : current)
                    if (!it->before.count(entry.first) && !it->after.count(entry.first))
                        delayed.insert(entry);
                writePortEvent(it->id, it->kind, "followup", current, surviving, readMs, "n/a");
                writePortEvent(it->id, it->kind, "delayed", current, delayed, readMs, "n/a");
            }
            it = pendingPortEvents_.erase(it);
        }
    }

    struct Row {
        std::vector<std::pair<std::string, std::string>> cols;
        void add(const std::string& k, const std::string& v) { cols.emplace_back(k, v); }
        void add(const std::string& k, double v, int prec) {
            std::ostringstream o;
            o << std::fixed << std::setprecision(prec) << v;
            cols.emplace_back(k, o.str());
        }
        template <class T>
        void add(const std::string& k, T v) { cols.emplace_back(k, std::to_string(v)); }
    };

    void finishFrame(double dt) {
        ++totalFrames_;
        frameDt_.add(dt);
        updates_.add(cur_.update);
        renderers_.add(cur_.renderer);
        draws_.add(cur_.draw);
        publishes_.add(cur_.publish);
        if (cur_.gpuFinish > 0) gpuFinish_.add(cur_.gpuFinish);
        frames_.add(dt);
        if (dt > 50) ++hitch50_;
        if (dt > 100) ++hitch100_;
        if (dt > 250) ++hitch250_;
        if (dt > 1000) ++hitch1000_;
        if (dt >= HITCH_LOG_MS && hitchLogs_ < MAX_HITCH_LOGS_PER_INTERVAL) {
            ++hitchLogs_;
            ofLogWarning("Diag") << "HITCH frame=" << (int)dt << "ms: update=" << (int)cur_.update
                << " (renderer=" << (int)cur_.renderer << " load=" << (int)cur_.load
                << " destroy=" << (int)cur_.destroy << " audio=" << (int)cur_.audio << ")"
                << " draw=" << (int)cur_.draw << " (publish=" << (int)cur_.publish << ")"
                << " gpuFinish=" << (int)cur_.gpuFinish
                << " other(swap/vsync)=" << (int)(dt - cur_.update - cur_.draw);
        }
    }

    void resetInterval() {
        frames_ = frameDt_ = updates_ = renderers_ = draws_ = publishes_ = gpuFinish_ = Stat{};
        loads_ = closes_ = destroys_ = audioLoads_ = Stat{};
        videoUpdates_ = currentVideoUpdates_ = preloadedVideoUpdates_ = Stat{};
        hitch50_ = hitch100_ = hitch250_ = hitch1000_ = 0;
        hitchLogs_ = 0;
        loadFails_ = destroyedSlots_ = transitions_ = preloadStalls_ = 0;
        vidNewFrames_ = playingSlotFrames_ = 0;
        videoLoadedUpdateCount_ = videoNewFrameCount_ = 0;
    }

    static long long nowMs() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    // Runs off the main thread, so it still works while the main thread is blocked.
    void watchdogLoop() {
        long long capturedBeat = -1;
        unsigned long long captures = 0;
        while (!watchdogStop_) {
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            long long beat = lastBeatMs_.load();
            if (beat == capturedBeat) continue;
            if (nowMs() - beat < (long long)STALL_CAPTURE_AFTER_MS) continue;
            capturedBeat = beat;
            ++captures;
            captureStall(captures);
        }
    }

    void captureStall(unsigned long long n) {
        const std::string pid = std::to_string(getpid());
        const std::string base = dir_ + "/stall_" + stamp_ + "_" + std::to_string(n);
        ofLogWarning("Diag") << "STALL > " << (int)STALL_CAPTURE_AFTER_MS << " ms, capturing " << base << "_*.txt";
        // sample shows exactly where each thread (main thread especially) is blocked.
        std::string cmd =
            "/usr/bin/sample " + pid + " 3 1 -file '" + base + "_sample.txt' > /dev/null 2>&1; "
            "( date; echo '=== top (2 samples)'; /usr/bin/top -l 2 -s 1 -n 12 -o cpu; "
            "echo '=== vm_stat'; /usr/bin/vm_stat; "
            "echo '=== pmset therm'; /usr/bin/pmset -g therm; "
            "echo '=== GPU'; /usr/sbin/ioreg -r -c IOAccelerator -w0 | grep PerformanceStatistics; "
            "echo '=== os log, last 60 s (errors, faults, media/GPU/system processes)'; "
            "/usr/bin/log show --last 60s --info --predicate "
            "'messageType == error OR messageType == fault OR process == \"VTDecoderXPCService\" "
            "OR process == \"mediaserverd\" OR process == \"kernel\" OR process == \"WindowServer\" "
            "OR process == \"powerd\" OR process == \"thermalmonitord\"' | tail -n 400 "
            ") > '" + base + "_system.txt' 2>&1";
        std::system(cmd.c_str());
    }

    void capturePortSpace(const std::string& label, double uptimeSec) {
        ipc_info_space_t spaceInfo{};
        ipc_info_name_array_t names = nullptr;
        mach_msg_type_number_t nameCount = 0;
        ipc_info_tree_name_array_t tree = nullptr;
        mach_msg_type_number_t treeCount = 0;
        const kern_return_t result = mach_port_space_info(
            mach_task_self(), &spaceInfo, &names, &nameCount, &tree, &treeCount);
        if (result != KERN_SUCCESS) {
            ofLogError("Diag") << "mach_port_space_info failed: " << mach_error_string(result);
            return;
        }

        struct RightCounts {
            unsigned int send = 0;
            unsigned int receive = 0;
            unsigned int sendOnce = 0;
            unsigned int portSet = 0;
            unsigned int deadName = 0;
            unsigned int deadNameRequests = 0;
            unsigned int setRequests = 0;
            unsigned int delayedSetRequests = 0;
            unsigned int named = 0;
            unsigned long long sendUserRefs = 0;
        } counts;

        for (mach_msg_type_number_t i = 0; i < nameCount; ++i) {
            const mach_port_type_t type = names[i].iin_type;
            if (type == MACH_PORT_TYPE_NONE) continue;
            ++counts.named;
            if (type & MACH_PORT_TYPE_SEND) {
                ++counts.send;
                counts.sendUserRefs += names[i].iin_urefs;
            }
            if (type & MACH_PORT_TYPE_RECEIVE) ++counts.receive;
            if (type & MACH_PORT_TYPE_SEND_ONCE) ++counts.sendOnce;
            if (type & MACH_PORT_TYPE_PORT_SET) ++counts.portSet;
            if (type & MACH_PORT_TYPE_DEAD_NAME) ++counts.deadName;
            if (type & MACH_PORT_TYPE_DNREQUEST) ++counts.deadNameRequests;
            if (type & MACH_PORT_TYPE_SPREQUEST) ++counts.setRequests;
            if (type & MACH_PORT_TYPE_SPREQUEST_DELAYED) ++counts.delayedSetRequests;
        }

        const std::string path = dir_ + "/portspace_" + stamp_ + "_" + label + ".txt";
        std::ofstream out(path);
        if (!out) {
            ofLogError("Diag") << "Could not write Mach port breakdown: " << path;
        } else {
            out << "timestamp=" << ofGetTimestampString("%Y-%m-%d %H:%M:%S") << "\n"
                << "uptime_seconds=" << std::fixed << std::setprecision(1) << uptimeSec << "\n"
                << "pid=" << getpid() << "\n"
                << "mach_port_space_info_result=" << result << "\n"
                << "table_size=" << spaceInfo.iis_table_size << "\n"
                << "table_entries_returned=" << nameCount << "\n"
                << "named_ports=" << counts.named << "\n"
                << "send_right_names=" << counts.send << "\n"
                << "send_user_references=" << counts.sendUserRefs << "\n"
                << "receive_right_names=" << counts.receive << "\n"
                << "send_once_right_names=" << counts.sendOnce << "\n"
                << "port_set_names=" << counts.portSet << "\n"
                << "dead_name_right_names=" << counts.deadName << "\n"
                << "dead_name_requests=" << counts.deadNameRequests << "\n"
                << "set_requests=" << counts.setRequests << "\n"
                << "delayed_set_requests=" << counts.delayedSetRequests << "\n"
                << "\n# active entries: name type rights urefs object_id\n";
            for (mach_msg_type_number_t i = 0; i < nameCount; ++i) {
                const mach_port_type_t type = names[i].iin_type;
                if (type == MACH_PORT_TYPE_NONE) continue;
                std::string rights;
                auto addRight = [&rights](const char* right) {
                    if (!rights.empty()) rights += "|";
                    rights += right;
                };
                if (type & MACH_PORT_TYPE_SEND) addRight("send");
                if (type & MACH_PORT_TYPE_RECEIVE) addRight("receive");
                if (type & MACH_PORT_TYPE_SEND_ONCE) addRight("send_once");
                if (type & MACH_PORT_TYPE_PORT_SET) addRight("port_set");
                if (type & MACH_PORT_TYPE_DEAD_NAME) addRight("dead_name");
                if (type & MACH_PORT_TYPE_DNREQUEST) addRight("dead_name_request");
                if (type & MACH_PORT_TYPE_SPREQUEST) addRight("set_request");
                if (type & MACH_PORT_TYPE_SPREQUEST_DELAYED) addRight("delayed_set_request");
                out << std::hex << "0x" << names[i].iin_name
                    << " 0x" << names[i].iin_type
                    << std::dec << " " << rights << " " << names[i].iin_urefs
                    << std::hex << " 0x" << names[i].iin_object
                    << std::dec << "\n";
            }
            out.flush();
            if (!out) ofLogError("Diag") << "Error writing Mach port breakdown: " << path;
            else ofLogNotice("Diag") << "Mach port breakdown -> " << path
                << " | names=" << counts.named << " send=" << counts.send
                << " receive=" << counts.receive << " dead=" << counts.deadName;
        }

        if (names)
            vm_deallocate(mach_task_self(), (vm_address_t)names, nameCount * sizeof(*names));
        if (tree)
            vm_deallocate(mach_task_self(), (vm_address_t)tree, treeCount * sizeof(*tree));
    }

    void openFiles() {
        stamp_ = ofGetTimestampString("%Y%m%d_%H%M%S");
        dir_ = ofToDataPath("diagnostics", true);
        ofDirectory::createDirectory(dir_, true, true);
        csvPath_ = dir_ + "/diag_" + stamp_ + ".csv";
        ofLogNotice("Diag") << "Writing diagnostics to " << csvPath_;
    }

    void writeCsv(const Row& r) {
        std::ofstream f(csvPath_, std::ios::app);
        if (!f) return;
        if (!headerWritten_) {
            for (size_t i = 0; i < r.cols.size(); ++i) f << (i ? "," : "") << r.cols[i].first;
            f << "\n";
            headerWritten_ = true;
        }
        for (size_t i = 0; i < r.cols.size(); ++i) f << (i ? "," : "") << r.cols[i].second;
        f << std::endl;
    }

    // Runs in a detached background shell so it can't stall the render loop.
    void takeSnapshot() {
        ++snapshotCount_;
        const std::string pid = std::to_string(getpid());
        const std::string path = dir_ + "/snap_" + stamp_ + "_" + std::to_string(snapshotCount_) + ".txt";
        const std::string cmd =
            "( date; "
            "echo '=== footprint'; /usr/bin/footprint " + pid + "; "
            "echo '=== vmmap -summary'; /usr/bin/vmmap -summary " + pid + "; "
            "echo '=== GPU (ioreg IOAccelerator)'; /usr/sbin/ioreg -r -c IOAccelerator -w0 | grep PerformanceStatistics; "
            "echo '=== thermal'; /usr/bin/pmset -g therm; "
            "echo '=== top'; /usr/bin/top -l 1 -n 8 -o cpu "
            ") > '" + path + "' 2>&1 &";
        std::system(cmd.c_str());
        ofLogNotice("Diag") << "Snapshot #" << snapshotCount_ << " -> " << path;

        // heap: malloc class histogram by size every snapshot. leaks: first snapshot
        // (baseline) and then every 4th. Both run on a forked corpse, so the app is
        // only paused briefly, and in a separate background job.
        const std::string base = dir_ + "/snap_" + stamp_ + "_" + std::to_string(snapshotCount_);
        std::string heapCmd =
            "( /usr/bin/heap --forkCorpse -s -H " + pid + " > '" + base + "_heap.txt' 2>&1";
        if (snapshotCount_ == 1 || snapshotCount_ % 4 == 0)
            heapCmd += "; /usr/bin/leaks --forkCorpse --groupByType " + pid + " > '" + base + "_leaks.txt' 2>&1";
        heapCmd += " ) &";
        std::system(heapCmd.c_str());
    }

    bool started_ = false;
    std::atomic<long long> lastBeatMs_{0};
    std::atomic<bool> watchdogStop_{false};
    std::thread watchdog_;
    Clock::time_point startTime_, lastReport_, lastSnapshot_, lastFrameStart_;
    double nextPortSpaceSnapshotSec_ = PORT_SPACE_INTERVAL_SEC;
    FrameTimes cur_;
    long long totalFrames_ = 0;
    int snapshotCount_ = 0;
    bool headerWritten_ = false;
    std::string stamp_, dir_, csvPath_;
    ProcStats prevProc_;
    std::array<Clock::time_point, static_cast<size_t>(PortEventKind::Count)> lastPortEvent_{};
    std::array<bool, static_cast<size_t>(PortEventKind::Count)> portEventSampled_{};
    unsigned long long portEventId_ = 0;
    std::vector<PendingPortEvent> pendingPortEvents_;

    Stat frames_, frameDt_, updates_, renderers_, draws_, publishes_, gpuFinish_;
    Stat loads_, closes_, destroys_, audioLoads_;
    Stat videoUpdates_, currentVideoUpdates_, preloadedVideoUpdates_;
    long long hitch50_ = 0, hitch100_ = 0, hitch250_ = 0, hitch1000_ = 0;
    int hitchLogs_ = 0;
    long long loadFails_ = 0, destroyedSlots_ = 0, transitions_ = 0, preloadStalls_ = 0;
    long long vidNewFrames_ = 0, playingSlotFrames_ = 0;
    long long videoLoadedUpdateCount_ = 0, videoNewFrameCount_ = 0;
    long long totalLoads_ = 0, totalCloses_ = 0;
};

inline Monitor& monitor() {
    static Monitor m;
    return m;
}

// Adds elapsed ms to a counter on scope exit.
struct ScopedMs {
    double& target;
    Clock::time_point t0 = Clock::now();
    explicit ScopedMs(double& t) : target(t) {}
    ~ScopedMs() { target += msSince(t0); }
};

inline bool loadVideo(ofVideoPlayer& p, const std::string& path) {
    auto event = monitor().beginPortEvent(PortEventKind::VideoLoad);
    auto t0 = Clock::now();
    bool ok = p.load(path);
    monitor().noteLoad(msSince(t0), ok, path);
    monitor().endPortEvent(std::move(event), ok ? "ok" : "failed");
    return ok;
}

inline void updateVideo(ofVideoPlayer& p, bool currentPlayer, const std::string& path) {
    auto t0 = Clock::now();
    p.update();
    const double ms = msSince(t0);
    const bool loaded = p.isLoaded();
    const bool frameNew = loaded && p.isFrameNew();
    monitor().noteVideoUpdate(ms, currentPlayer, loaded, frameNew, path);
}

inline void closeVideo(ofVideoPlayer& p) {
    auto event = monitor().beginPortEvent(PortEventKind::VideoClose);
    auto t0 = Clock::now();
    p.close();
    monitor().noteClose(msSince(t0));
    monitor().endPortEvent(std::move(event));
}

}  // namespace Diag
