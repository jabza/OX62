#include "sound.hpp"

#include <errno.h>
#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>

#include <algorithm>
#include <mutex>
#include <utility>

#include "log.hpp"

namespace ox {
namespace {
constexpr int again_ms = 500;
// From the moment PipeWire has handed over the last sample until it's out of the wire, on top of the delay
// PipeWire knows of: the piece being played, and the way through the radio chip.
constexpr Millis tail(50);

// The program's one connection to PipeWire, shared by all its streams. Its members are only touched on
// PipeWire's thread or with its lock held.
class Connection {
public:
    static std::shared_ptr<Connection> get();
    ~Connection();
    void add(SoundStream* s);
    void remove(SoundStream* s);
    // Puts right in a moment whatever is broken by then.
    void repair_soon();
    // Ends it now, and frees it on PipeWire's thread. Its word that all was played may be waiting there, and
    // would look for a stream that is gone: PipeWire 1.0 doesn't look for such words at all, and 1.6 only on
    // its own thread.
    void let_go(pw_stream* stream);

private:
    Connection();
    void repair();
    void connect();
    void disconnect();
    void bury();

    pw_thread_loop* thread_;
    pw_context* context_ = nullptr;
    pw_core* core_ = nullptr;
    spa_source *timer_ = nullptr, *burying_ = nullptr;
    spa_hook listener_{};
    bool lost_ = false;
    std::vector<SoundStream*> streams_;
    std::vector<pw_stream*> old_;  // ended, and not yet freed
};
}  // namespace

class SoundStream {
public:
    SoundStream(std::string node, int rate, spa_audio_format format, spa_direction direction)
        : node_(std::move(node)), rate_(rate), format_(format), direction_(direction) {}
    ~SoundStream() {
        if (connection_) connection_->remove(this);
    }
    // Gets a piece that was heard, or a piece to fill. Answers how much of it was used.
    std::function<uint32_t(void* data, uint32_t bytes)> on_piece;
    std::function<void(Millis delay)> on_end;
    // When the first sample of the piece that on_piece has now was heard, or will be played.
    std::chrono::steady_clock::time_point moment() const { return moment_; }

    void start() {
        connection_ = Connection::get();
        connection_->add(this);
    }
    void open(pw_core* core);
    void close();
    bool working() const { return stream_ && !broken_; }

private:
    void process();
    void hear(pw_buffer* b);
    void play(pw_buffer* b);
    void drained();
    int64_t way_ns(const pw_time& t, uint64_t samples) const;

    std::shared_ptr<Connection> connection_;
    const std::string node_;
    const int rate_;
    const spa_audio_format format_;
    const spa_direction direction_;
    pw_stream* stream_ = nullptr;
    spa_hook listener_{};
    bool broken_ = false, ended_ = false, told_ = false;
    std::chrono::steady_clock::time_point moment_;
};

// ---- Connection

namespace {
std::shared_ptr<Connection> Connection::get() {
    static std::mutex mutex;
    static std::weak_ptr<Connection> only;
    std::lock_guard lock(mutex);
    auto c = only.lock();
    if (!c) only = c = std::shared_ptr<Connection>(new Connection);
    return c;
}

Connection::Connection() {
    static std::once_flag once;
    std::call_once(once, [] { pw_init(nullptr, nullptr); });
    thread_ = pw_thread_loop_new("sound", nullptr);
    context_ = thread_ ? pw_context_new(pw_thread_loop_get_loop(thread_), nullptr, 0) : nullptr;
    if (!context_) throw std::runtime_error("PipeWire can't be used in this program");
    timer_ = pw_loop_add_timer(
        pw_thread_loop_get_loop(thread_),
        [](void* data, uint64_t) { static_cast<Connection*>(data)->repair(); }, this);
    burying_ = pw_loop_add_event(
        pw_thread_loop_get_loop(thread_),
        [](void* data, uint64_t) { static_cast<Connection*>(data)->bury(); }, this);
    pw_thread_loop_start(thread_);
}

Connection::~Connection() {
    pw_thread_loop_stop(thread_);
    disconnect();
    pw_loop_destroy_source(pw_thread_loop_get_loop(thread_), timer_);
    pw_loop_destroy_source(pw_thread_loop_get_loop(thread_), burying_);
    pw_context_destroy(context_);
    pw_thread_loop_destroy(thread_);
}

void Connection::add(SoundStream* s) {
    pw_thread_loop_lock(thread_);
    streams_.push_back(s);
    if (!lost_) repair();  // or else PipeWire's thread is about to
    pw_thread_loop_unlock(thread_);
}

void Connection::remove(SoundStream* s) {
    pw_thread_loop_lock(thread_);
    std::erase(streams_, s);
    s->close();
    pw_thread_loop_unlock(thread_);
}

void Connection::repair_soon() {
    timespec soon{0, again_ms * 1000000L};
    pw_loop_update_timer(pw_thread_loop_get_loop(thread_), timer_, &soon, nullptr, false);
}

void Connection::repair() {
    if (lost_) disconnect();
    if (!core_) connect();
    if (!core_) return repair_soon();
    for (auto* s : streams_)
        if (!s->working()) s->open(core_);
}

void Connection::let_go(pw_stream* stream) {
    pw_stream_disconnect(stream);  // nothing new comes from it after this
    old_.push_back(stream);
    pw_loop_signal_event(pw_thread_loop_get_loop(thread_), burying_);
}

// Only on PipeWire's thread, or when that has ended.
void Connection::bury() {
    // Whatever waits is handed out first, also the words of those that are about to go.
    pw_loop_invoke(pw_thread_loop_get_loop(thread_), nullptr, 0, nullptr, 0, false, nullptr);
    for (auto* stream : std::exchange(old_, {})) pw_stream_destroy(stream);
}

void Connection::connect() {
    core_ = pw_context_connect(context_, nullptr, 0);
    if (!core_) return;
    static const pw_core_events events = [] {
        pw_core_events e{};
        e.version = PW_VERSION_CORE_EVENTS;
        e.error = [](void* data, uint32_t id, int, int res, const char*) {
            if (id != PW_ID_CORE || res != -EPIPE) return;
            log_warning("PipeWire stopped. Waiting for it to come back");
            static_cast<Connection*>(data)->lost_ = true;
            static_cast<Connection*>(data)->repair_soon();
        };
        return e;
    }();
    listener_ = {};
    pw_core_add_listener(core_, &listener_, &events, this);
}

void Connection::disconnect() {
    for (auto* s : streams_) s->close();
    bury();
    if (core_) pw_core_disconnect(core_);
    core_ = nullptr;
    lost_ = false;
}
}  // namespace

// ---- SoundStream

namespace {
// Each piece has to be there within 20 ms, and one that's late is a hole in what is on the air. The service's
// LimitRTPRIO says whether this thread may go before the decoders.
bool go_first() {
    sched_param first{};
    first.sched_priority = 10;
    return pthread_setschedparam(pthread_self(), SCHED_FIFO, &first) == 0;
}
}  // namespace

void SoundStream::open(pw_core* core) {
    close();
    if (ended_) return drained();  // PipeWire went away during the last bit, which can't be played again
    const bool plays = direction_ == PW_DIRECTION_OUTPUT;
    // Only ever this place: a stream that ends up somewhere else could put a sound on the air.
    auto* props = pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY,
                                    plays ? "Playback" : "Capture", "target.object", node_.c_str(),
                                    "node.dont-reconnect", "true", "node.dont-fallback", "true", nullptr);
    stream_ = pw_stream_new(core, program_invocation_short_name, props);
    broken_ = !stream_;
    if (broken_) return connection_->repair_soon();

    static const pw_stream_events events = [] {
        pw_stream_events e{};
        e.version = PW_VERSION_STREAM_EVENTS;
        e.state_changed = [](void* data, pw_stream_state, pw_stream_state now, const char*) {
            auto* s = static_cast<SoundStream*>(data);
            if (now != PW_STREAM_STATE_ERROR && now != PW_STREAM_STATE_UNCONNECTED) return;
            s->broken_ = true;
            s->connection_->repair_soon();
        };
        e.process = [](void* data) { static_cast<SoundStream*>(data)->process(); };
        e.drained = [](void* data) { static_cast<SoundStream*>(data)->drained(); };
        return e;
    }();
    listener_ = {};
    pw_stream_add_listener(stream_, &listener_, &events, this);

    spa_audio_info_raw info{};
    info.format = format_;
    info.rate = static_cast<uint32_t>(rate_);
    info.channels = 1;
    info.position[0] = SPA_AUDIO_CHANNEL_MONO;
    uint8_t space[1024];
    spa_pod_builder builder{};
    spa_pod_builder_init(&builder, space, sizeof space);
    const spa_pod* format = spa_format_audio_raw_build(&builder, SPA_PARAM_EnumFormat, &info);
    if (pw_stream_connect(
            stream_, direction_, PW_ID_ANY,
            static_cast<pw_stream_flags>(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS), &format,
            1) < 0) {
        broken_ = true;
        connection_->repair_soon();
    }
}

void SoundStream::close() {
    if (!stream_) return;
    spa_hook_remove(&listener_);
    connection_->let_go(stream_);
    stream_ = nullptr;
    broken_ = false;
}

void SoundStream::process() {
    [[maybe_unused]] thread_local const bool once = go_first();
    if (ended_) return;
    pw_buffer* b = pw_stream_dequeue_buffer(stream_);
    if (!b) return;
    if (b->buffer->datas[0].data) direction_ == PW_DIRECTION_INPUT ? hear(b) : play(b);
    pw_stream_queue_buffer(stream_, b);
    if (ended_) pw_stream_flush(stream_, true);
}

// How long a sample is on its way: through PipeWire and the sound card, and behind these others.
int64_t SoundStream::way_ns(const pw_time& t, uint64_t samples) const {
    constexpr int64_t second = 1'000'000'000;
    const int64_t graph = t.rate.denom ? t.delay * second * t.rate.num / t.rate.denom : 0;
    return graph + static_cast<int64_t>((t.buffered + samples) * second / static_cast<uint64_t>(rate_));
}

void SoundStream::hear(pw_buffer* b) {
    const spa_data& d = b->buffer->datas[0];
    const uint32_t offset = std::min(d.chunk->offset, d.maxsize);
    const uint32_t bytes = std::min(d.chunk->size, d.maxsize - offset);
    pw_time t{};
    pw_stream_get_time_n(stream_, &t, sizeof t);
    const int64_t came = b->time ? static_cast<int64_t>(b->time) : t.now;
    const uint64_t samples = bytes / (format_ == SPA_AUDIO_FORMAT_S16 ? sizeof(int16_t) : sizeof(float));
    moment_ = std::chrono::steady_clock::time_point(std::chrono::nanoseconds(came - way_ns(t, samples)));
    on_piece(static_cast<char*>(d.data) + offset, bytes);
}

void SoundStream::play(pw_buffer* b) {
    const spa_data& d = b->buffer->datas[0];
    constexpr uint32_t sample = sizeof(float);
    uint32_t room = d.maxsize / sample * sample;
    if (b->requested) room = std::min<uint64_t>(room, b->requested * sample);
    pw_time t{};
    pw_stream_get_time_n(stream_, &t, sizeof t);
    const int64_t now = t.now ? t.now : std::chrono::steady_clock::now().time_since_epoch().count();
    moment_ = std::chrono::steady_clock::time_point(std::chrono::nanoseconds(now + way_ns(t, t.queued)));
    const uint32_t used = on_piece(d.data, room);
    std::fill_n(static_cast<char*>(d.data) + used, room - used, 0);
    d.chunk->offset = 0;
    d.chunk->stride = sample;
    d.chunk->size = room;
    ended_ = used < room;
}

void SoundStream::drained() {
    if (std::exchange(told_, true) || !on_end) return;
    pw_time t{};
    if (stream_) pw_stream_get_time_n(stream_, &t, sizeof t);
    const int64_t ms = t.rate.denom ? t.delay * 1000 * t.rate.num / t.rate.denom : 0;
    on_end(Millis(std::clamp<int64_t>(ms, 0, 2000)) + tail);
}

// ---- Listener and Player

namespace {
using Moment = std::chrono::steady_clock::time_point;

template <class Sample>
std::unique_ptr<SoundStream> listen(const std::string& node, int rate, spa_audio_format format,
                                    std::function<void(std::span<const Sample>, Moment)> fn, Loop* loop,
                                    std::weak_ptr<void> alive) {
    auto s = std::make_unique<SoundStream>(node, rate, format, PW_DIRECTION_INPUT);
    s->on_piece = [fn = std::move(fn), loop, alive, s = s.get()](void* data, uint32_t bytes) {
        const std::span<const Sample> piece(static_cast<const Sample*>(data), bytes / sizeof(Sample));
        if (piece.empty()) return bytes;
        if (loop)
            loop->post([fn, alive, at = s->moment(), copy = std::vector<Sample>(piece.begin(), piece.end())] {
                if (alive.lock()) fn(copy, at);
            });
        else
            fn(piece, s->moment());
        return bytes;
    };
    s->start();
    return s;
}
}  // namespace

Listener::Listener(const std::string& node, int rate, Heard fn, Loop* loop)
    : Listener(node, rate, HeardAt([fn = std::move(fn)](std::span<const float> s, Moment) { fn(s); }), loop) {
}
Listener::Listener(const std::string& node, int rate, Heard16 fn, Loop* loop)
    : stream_(listen<int16_t>(
          node, rate, SPA_AUDIO_FORMAT_S16,
          [fn = std::move(fn)](std::span<const int16_t> s, Moment) { fn(s); }, loop, alive_)) {}
Listener::Listener(const std::string& node, int rate, HeardAt fn, Loop* loop)
    : stream_(listen<float>(node, rate, SPA_AUDIO_FORMAT_F32, std::move(fn), loop, alive_)) {}
Listener::~Listener() = default;

Player::Fill Player::all_of(std::vector<float> samples) {
    return [samples = std::move(samples), at = size_t{0}](std::span<float> room) mutable {
        const size_t n = std::min(room.size(), samples.size() - at);
        std::copy_n(samples.begin() + static_cast<ptrdiff_t>(at), n, room.begin());
        at += n;
        return n;
    };
}

Player::Player(Loop& loop, const std::string& node, int rate, Fill fill, std::function<void()> done)
    : Player(loop, node, rate,
             FillFor([fill = std::move(fill)](std::span<float> room, Moment) { return fill(room); }),
             std::move(done)) {}

Player::Player(Loop& loop, const std::string& node, int rate, FillFor fill, std::function<void()> done)
    : stream_(std::make_unique<SoundStream>(node, rate, SPA_AUDIO_FORMAT_F32, PW_DIRECTION_OUTPUT)) {
    stream_->on_piece = [fill = std::move(fill), s = stream_.get()](void* data, uint32_t bytes) {
        const std::span<float> room(static_cast<float*>(data), bytes / sizeof(float));
        return static_cast<uint32_t>(std::min(fill(room, s->moment()), room.size()) * sizeof(float));
    };
    if (done)
        stream_->on_end = [&loop, done = std::move(done), alive = std::weak_ptr(alive_)](Millis delay) {
            loop.post([&loop, done, alive, delay] {
                if (alive.lock())
                    loop.after(delay, [done, alive] {
                        if (alive.lock()) done();
                    });
            });
        };
    stream_->start();
}
Player::~Player() = default;
}  // namespace ox
