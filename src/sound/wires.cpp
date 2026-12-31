#include "wires.hpp"

#include <errno.h>
#include <pipewire/pipewire.h>
#include <spa/param/props.h>
#include <spa/pod/builder.h>
#include <sys/epoll.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <stdexcept>
#include <utility>
#include <vector>

#include "common/log.hpp"

namespace ox {
namespace {
constexpr Millis again(500);
// After PipeWire has let go of a wire: what was already on its way to the sound card still comes out.
constexpr Millis tail(50);

std::string text(const spa_dict* props, const char* key) {
    const char* s = props ? spa_dict_lookup(props, key) : nullptr;
    return s ? s : "";
}
uint32_t number(const spa_dict* props, const char* key) {
    return static_cast<uint32_t>(std::strtoul(text(props, key).c_str(), nullptr, 10));
}
}  // namespace

struct Wires::Inside {
    struct Node {
        std::string name, kind;
    };
    struct Port {
        uint32_t node = 0, place = 0;
        bool out = false;
    };
    struct Link {
        uint32_t from = 0, to = 0;  // nodes
    };
    // One of our wires is a link for each of its channels.
    struct Made {
        pw_proxy* proxy = nullptr;
        spa_hook listener{};
        bool there = false, failed = false;
        Inside* in = nullptr;
    };
    struct Waiting {
        int seq;
        std::function<void()> fn;
    };

    Inside(Loop& l, std::function<void()> c) : loop(l), changed(std::move(c)) {}

    void connect();
    void disconnect();
    void lost();
    void work();
    void added(uint32_t id, const char* type, const spa_dict* props);
    void removed(uint32_t id);
    void soon(Millis when = Millis(0));
    void fit();
    std::vector<uint32_t> ports(uint32_t node, bool out) const;
    uint32_t find(const std::string& name) const;
    void make(const Wire& wire);
    std::unique_ptr<Made> link(uint32_t from, uint32_t from_port, uint32_t to, uint32_t to_port);
    void answered(int seq);

    Loop& loop;
    std::function<void()> changed;
    pw_loop* pipe = nullptr;
    pw_context* context = nullptr;
    pw_core* core = nullptr;
    pw_registry* registry = nullptr;
    spa_hook core_listener{}, registry_listener{};
    Loop::Id watch = 0, retry = 0, told = 0;
    std::map<uint32_t, Node> nodes;
    std::map<uint32_t, Port> all_ports;
    std::map<uint32_t, Link> links;
    std::set<Wire> wanted;
    std::map<Wire, std::vector<std::unique_ptr<Made>>> made;
    std::vector<Waiting> waiting;
    std::shared_ptr<void> alive = std::make_shared<char>();
};

// ---- The connection to PipeWire, on the service's own loop

void Wires::Inside::connect() {
    retry = 0;
    core = pw_context_connect(context, nullptr, 0);
    if (!core) {
        retry = loop.after(again, [this] { connect(); });
        return;
    }
    static const pw_core_events core_events = [] {
        pw_core_events e{};
        e.version = PW_VERSION_CORE_EVENTS;
        e.done = [](void* data, uint32_t id, int seq) {
            if (id == PW_ID_CORE) static_cast<Inside*>(data)->answered(seq);
        };
        e.error = [](void* data, uint32_t id, int, int res, const char*) {
            if (id == PW_ID_CORE && res == -EPIPE) static_cast<Inside*>(data)->lost();
        };
        return e;
    }();
    core_listener = {};
    pw_core_add_listener(core, &core_listener, &core_events, this);

    static const pw_registry_events registry_events = [] {
        pw_registry_events e{};
        e.version = PW_VERSION_REGISTRY_EVENTS;
        e.global = [](void* data, uint32_t id, uint32_t, const char* type, uint32_t, const spa_dict* props) {
            static_cast<Inside*>(data)->added(id, type, props);
        };
        e.global_remove = [](void* data, uint32_t id) { static_cast<Inside*>(data)->removed(id); };
        return e;
    }();
    registry = pw_core_get_registry(core, PW_VERSION_REGISTRY, 0);
    registry_listener = {};
    pw_registry_add_listener(registry, &registry_listener, &registry_events, this);
    work();
}

// Not from inside one of PipeWire's own calls.
void Wires::Inside::lost() {
    if (!retry)
        retry = loop.after(again, [this] {
            disconnect();
            connect();
        });
    soon();
}

void Wires::Inside::disconnect() {
    for (auto& [wire, parts] : made)
        for (auto& part : parts)
            if (part->proxy) pw_proxy_destroy(part->proxy);
    made.clear();
    nodes.clear();
    all_ports.clear();
    links.clear();
    if (registry) pw_proxy_destroy(reinterpret_cast<pw_proxy*>(registry));
    if (core) pw_core_disconnect(core);
    registry = nullptr;
    core = nullptr;
    for (auto& w : std::exchange(waiting, {})) loop.post(std::move(w.fn));
}

void Wires::Inside::work() {
    pw_loop_enter(pipe);
    while (pw_loop_iterate(pipe, 0) > 0) {
    }
    pw_loop_leave(pipe);
}

void Wires::Inside::answered(int seq) {
    for (auto& w : waiting)
        if (w.seq == seq) loop.after(tail, std::exchange(w.fn, {}));
    std::erase_if(waiting, [](const Waiting& w) { return !w.fn; });
}

// ---- What is there

void Wires::Inside::added(uint32_t id, const char* type, const spa_dict* props) {
    const std::string kind = type;
    if (kind == PW_TYPE_INTERFACE_Node)
        nodes[id] = {text(props, PW_KEY_NODE_NAME), text(props, PW_KEY_MEDIA_CLASS)};
    else if (kind == PW_TYPE_INTERFACE_Port)
        all_ports[id] = {number(props, PW_KEY_NODE_ID), number(props, PW_KEY_PORT_ID),
                         text(props, PW_KEY_PORT_DIRECTION) == "out"};
    else if (kind == PW_TYPE_INTERFACE_Link)
        links[id] = {number(props, PW_KEY_LINK_OUTPUT_NODE), number(props, PW_KEY_LINK_INPUT_NODE)};
    else
        return;
    soon();
}

void Wires::Inside::removed(uint32_t id) {
    if (nodes.erase(id) + all_ports.erase(id) + links.erase(id)) soon();
}

// Things come and go in groups, so everyone hears of them once.
void Wires::Inside::soon(Millis when) {
    if (!told)
        told = loop.after(when, [this] {
            told = 0;
            fit();
            changed();
        });
}

uint32_t Wires::Inside::find(const std::string& name) const {
    for (const auto& [id, node] : nodes)
        if (node.name == name) return id;
    return SPA_ID_INVALID;
}

std::vector<uint32_t> Wires::Inside::ports(uint32_t node, bool out) const {
    std::vector<std::pair<uint32_t, uint32_t>> found;
    for (const auto& [id, port] : all_ports)
        if (port.node == node && port.out == out) found.emplace_back(port.place, id);
    std::sort(found.begin(), found.end());
    std::vector<uint32_t> ids;
    for (const auto& [place, id] : found) ids.push_back(id);
    return ids;
}

// ---- Making and breaking wires

void Wires::Inside::fit() {
    for (auto it = made.begin(); it != made.end();) {
        const bool broken = std::any_of(it->second.begin(), it->second.end(),
                                        [](const auto& part) { return !part->proxy || part->failed; });
        if (wanted.contains(it->first) && !broken) {
            ++it;
            continue;
        }
        for (auto& part : it->second)
            if (part->proxy) pw_proxy_destroy(part->proxy);
        it = made.erase(it);
    }
    if (!core || retry) return;
    for (const Wire& wire : wanted)
        if (!made.contains(wire)) make(wire);
    work();
}

void Wires::Inside::make(const Wire& wire) {
    const uint32_t from = find(wire.from), to = find(wire.to);
    if (from == SPA_ID_INVALID || to == SPA_ID_INVALID) return;
    const auto out = ports(from, true), in = ports(to, false);
    if (out.empty() || in.empty()) return;
    // Mono goes to left and right. Left and right of everything here are the same, so mono only gets the
    // left.
    auto& parts = made[wire];
    for (size_t i = 0; i < in.size(); ++i) parts.push_back(link(from, out[i % out.size()], to, in[i]));
}

std::unique_ptr<Wires::Inside::Made> Wires::Inside::link(uint32_t from, uint32_t from_port, uint32_t to,
                                                         uint32_t to_port) {
    // Without object.linger, PipeWire takes the wire away together with this program.
    auto* props = pw_properties_new(nullptr, nullptr);
    pw_properties_setf(props, PW_KEY_LINK_OUTPUT_NODE, "%u", from);
    pw_properties_setf(props, PW_KEY_LINK_OUTPUT_PORT, "%u", from_port);
    pw_properties_setf(props, PW_KEY_LINK_INPUT_NODE, "%u", to);
    pw_properties_setf(props, PW_KEY_LINK_INPUT_PORT, "%u", to_port);
    auto m = std::make_unique<Made>();
    m->in = this;
    m->proxy = static_cast<pw_proxy*>(pw_core_create_object(core, "link-factory", PW_TYPE_INTERFACE_Link,
                                                            PW_VERSION_LINK, &props->dict, 0));
    pw_properties_free(props);
    if (!m->proxy) return m;
    static const pw_proxy_events events = [] {
        pw_proxy_events e{};
        e.version = PW_VERSION_PROXY_EVENTS;
        e.bound = [](void* data, uint32_t) {
            auto* made = static_cast<Made*>(data);
            made->there = true;
            made->in->soon();
        };
        e.removed = [](void* data) {
            auto* made = static_cast<Made*>(data);
            made->there = false;
            pw_proxy_destroy(made->proxy);
        };
        e.destroy = [](void* data) {
            auto* made = static_cast<Made*>(data);
            spa_hook_remove(&made->listener);
            made->proxy = nullptr;
        };
        e.error = [](void* data, int, int, const char* message) {
            log_warning(std::string("A wire couldn't be made: ") + message);
            auto* made = static_cast<Made*>(data);
            made->there = false;
            made->failed = true;
            made->in->soon(again);
        };
        return e;
    }();
    pw_proxy_add_listener(m->proxy, &m->listener, &events, m.get());
    return m;
}

// ---- From outside

Wires::Wires(Loop& loop, std::function<void()> changed)
    : in_(std::make_unique<Inside>(loop, std::move(changed))) {
    pw_init(nullptr, nullptr);
    in_->pipe = pw_loop_new(nullptr);
    in_->context = in_->pipe ? pw_context_new(in_->pipe, nullptr, 0) : nullptr;
    if (!in_->context) throw std::runtime_error("PipeWire can't be used in this program");
    in_->watch = loop.watch(pw_loop_get_fd(in_->pipe), EPOLLIN, [this](uint32_t) { in_->work(); });
    in_->connect();
}

Wires::~Wires() {
    in_->loop.cancel(in_->watch);
    in_->loop.cancel(in_->retry);
    in_->loop.cancel(in_->told);
    in_->waiting.clear();
    in_->disconnect();
    pw_context_destroy(in_->context);
    pw_loop_destroy(in_->pipe);
}

void Wires::set(const std::set<Wire>& wires) {
    if (wires == in_->wanted) return;
    in_->wanted = wires;
    in_->fit();
}

bool Wires::connected(const Wire& wire) const {
    const auto it = in_->made.find(wire);
    return !in_->retry && it != in_->made.end() &&
           std::all_of(it->second.begin(), it->second.end(), [](const auto& part) { return part->there; });
}

void Wires::when_gone(std::function<void()> fn) {
    // With PipeWire gone, there are no wires.
    if (!in_->core || in_->retry) return in_->loop.post(std::move(fn));
    in_->waiting.push_back({pw_core_sync(in_->core, PW_ID_CORE, 0), std::move(fn)});
    in_->work();
}

std::string Wires::headset() const {
    for (const auto& [id, node] : in_->nodes)
        if (node.kind == "Audio/Sink" && node.name.starts_with("bluez_output.")) return node.name;
    return {};
}

std::string Wires::headset_mic() const {
    for (const auto& [id, node] : in_->nodes)
        if (node.kind == "Audio/Source" && node.name.starts_with("bluez_input.")) return node.name;
    return {};
}

bool Wires::played_to(const std::string& place) const {
    const uint32_t id = in_->find(place);
    return std::any_of(in_->links.begin(), in_->links.end(),
                       [&](const auto& l) { return l.second.to == id; });
}

bool Wires::listened_to(const std::string& place) const {
    const uint32_t id = in_->find(place);
    return std::any_of(in_->links.begin(), in_->links.end(), [&](const auto& l) {
        const auto to = in_->nodes.find(l.second.to);
        return l.second.from == id && to != in_->nodes.end() &&
               to->second.name != program_invocation_short_name &&
               !in_->made.contains({place, to->second.name});
    });
}

void Wires::set_volume(const std::string& place, double volume) {
    const uint32_t id = in_->find(place);
    if (!in_->registry || in_->retry || id == SPA_ID_INVALID) return;
    auto* node = static_cast<pw_proxy*>(
        pw_registry_bind(in_->registry, id, PW_TYPE_INTERFACE_Node, PW_VERSION_NODE, 0));
    if (!node) return;
    std::array<uint8_t, 512> space{};
    spa_pod_builder b{};
    spa_pod_builder_init(&b, space.data(), space.size());
    // Ears hear in steps like this, and so do other volume sliders in Linux.
    const std::array<float, 2> both{static_cast<float>(volume * volume * volume),
                                    static_cast<float>(volume * volume * volume)};
    const auto* pod = static_cast<const spa_pod*>(
        spa_pod_builder_add_object(&b, SPA_TYPE_OBJECT_Props, SPA_PARAM_Props, SPA_PROP_channelVolumes,
                                   SPA_POD_Array(sizeof(float), SPA_TYPE_Float, both.size(), both.data())));
    pw_node_set_param(reinterpret_cast<pw_node*>(node), SPA_PARAM_Props, 0, pod);
    pw_proxy_destroy(node);
    in_->work();
}
}  // namespace ox
