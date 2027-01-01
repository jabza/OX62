#include "fake_others.hpp"

#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>

namespace ox::system {
// ---- systemd

FakeSystemd::FakeSystemd(Bus& bus) : fake(bus, "org.freedesktop.systemd1", "/none") {
    const std::string manager = "org.freedesktop.systemd1.Manager";
    fake.method(manager, "Subscribe", "", [](const std::string&, const json&) { return json::array(); });
    for (const std::string what : {"Start", "Stop", "Restart"})
        fake.method(manager, what + "Unit", "o", [this, what](const std::string&, const json& a) {
            std::string entry = what + " " + a.at(0).get<std::string>();
            entry[0] = char(std::tolower(entry[0]));
            log.push_back(entry);
            if (!takes_jobs) throw FakeError("org.freedesktop.systemd1.TransactionIsDestructive", "no");
            const std::string job = "/org/freedesktop/systemd1/job/" + std::to_string(++job_);
            const char* result = works(entry) ? "done" : "failed";
            fake.bus().loop().after(Millis(10), [this, job, unit = a.at(0), result] {
                fake.signal("/org/freedesktop/systemd1", "org.freedesktop.systemd1.Manager", "JobRemoved",
                            "uoss", {1, job, unit, result});
            });
            return json::array({job});
        });
    for (const std::string what : {"PowerOff", "Reboot"})
        fake.method(manager, what, "", [this, what](const std::string&, const json&) {
            log.push_back(what);
            return json::array();
        });
}

// ---- BlueZ

FakeBlueZ::FakeBlueZ(Bus& bus, std::vector<Device> d) : devices(std::move(d)), fake(bus, "org.bluez", "/") {
    const std::string adapter = "org.bluez.Adapter1", device = "org.bluez.Device1",
                      manager = "org.bluez.AgentManager1";
    const auto nothing = json::array();
    const auto of = [this](const std::string& p) -> const Device& {
        return *std::ranges::find_if(devices, [&](const Device& x) { return path(x.address) == p; });
    };
    fake.method(manager, "RegisterAgent", "", [this, nothing](const std::string&, const json& a) {
        agent = fake.caller;
        log.push_back("agent " + a.at(1).get<std::string>());
        return nothing;
    });
    fake.method(manager, "RequestDefaultAgent", "",
                [nothing](const std::string&, const json&) { return nothing; });
    fake.method(adapter, "StartDiscovery", "", [this, nothing](const std::string& p, const json&) {
        log.push_back("find");
        fake.put(p, "org.bluez.Adapter1", {{"Discovering", variant("b", true)}});
        for (const auto& x : devices)
            if (fake.value(path(x.address), "org.bluez.Device1", "Address").is_null())
                fake.put(path(x.address), "org.bluez.Device1",
                         {{"Address", variant("s", x.address)},
                          {"Alias", variant("s", x.name)},
                          {"Icon", variant("s", x.icon)},
                          {"Adapter", variant("o", p)},
                          {"Paired", variant("b", false)},
                          {"Trusted", variant("b", false)},
                          {"Connected", variant("b", false)}});
        return nothing;
    });
    fake.method(adapter, "StopDiscovery", "", [this, nothing](const std::string& p, const json&) {
        log.push_back("stop finding");
        fake.put(p, "org.bluez.Adapter1", {{"Discovering", variant("b", false)}});
        return nothing;
    });
    fake.method(adapter, "RemoveDevice", "", [this, nothing](const std::string&, const json& a) {
        fake.remove(a.at(0));
        return nothing;
    });
    fake.method(device, "Pair", "", [this, of, nothing](const std::string& p, const json&) -> json {
        const Device& x = of(p);
        log.push_back("pair " + x.name);
        if (!x.answers) throw FakeError("org.bluez.Error.ConnectionAttemptFailed", "Page Timeout");
        pair(x);
        fake.put(p, "org.bluez.Device1", {{"Paired", variant("b", true)}});
        return nothing;
    });
    fake.method(device, "CancelPairing", "", [nothing](const std::string&, const json&) { return nothing; });
    fake.method(device, "Connect", "", [this, of, nothing](const std::string& p, const json&) -> json {
        const Device& x = of(p);
        log.push_back("connect " + x.name);
        if (!x.answers) throw FakeError("org.bluez.Error.Failed", "br-connection-page-timeout");
        fake.put(p, "org.bluez.Device1", {{"Connected", variant("b", true)}});
        fake.put(p, "org.bluez.Battery1", {{"Percentage", variant("y", 70)}});
        return nothing;
    });
    fake.method(device, "Disconnect", "", [this, nothing](const std::string& p, const json&) {
        fake.put(p, "org.bluez.Device1", {{"Connected", variant("b", false)}});
        return nothing;
    });
}

void FakeBlueZ::add_adapter(const std::string& name) {
    fake.put("/org/bluez/" + name, "org.bluez.Adapter1",
             {{"Powered", variant("b", false)}, {"Discovering", variant("b", false)}});
}

std::string FakeBlueZ::path(const std::string& address) const {
    std::string end = address;
    std::ranges::replace(end, ':', '_');
    return "/org/bluez/hci0/dev_" + end;
}

json FakeBlueZ::at(const std::string& address, const std::string& property) const {
    return fake.value(path(address), "org.bluez.Device1", property);
}

void FakeBlueZ::pair(const Device& device) {
    if (device.asks.empty()) return;
    const bool pin = device.asks == "pin";
    sd_bus_message *m = nullptr, *reply = nullptr;
    sd_bus_message_new_method_call(fake.bus().raw(), &m, agent.c_str(), "/org/ox62/System/bluetooth",
                                   "org.bluez.Agent1", pin ? "RequestPinCode" : "DisplayPasskey");
    if (pin)
        add_to_message(m, "o", json::array({path(device.address)}));
    else
        add_to_message(m, "ouq", {path(device.address), 1234, 0});
    // The answer comes on the loop, as the one who answers is in this same program.
    sd_bus_call_async(
        fake.bus().raw(), nullptr, m,
        [](sd_bus_message* r, void* self, sd_bus_error*) {
            const char* text = nullptr;
            if (!sd_bus_message_is_method_error(r, nullptr) && sd_bus_message_read(r, "s", &text) > 0)
                static_cast<FakeBlueZ*>(self)->code = text;
            return 0;
        },
        this, 0);
    sd_bus_message_unref(m);
    sd_bus_message_unref(reply);
}

// ---- RAUC

FakeRauc::FakeRauc(Bus& bus) : fake(bus, "de.pengutronix.rauc", "/none") {
    const std::string installer = "de.pengutronix.rauc.Installer";
    fake.put("/", installer, {{"LastError", variant("s", "")}});
    fake.method(installer, "Mark", "ss", [this](const std::string&, const json& a) -> json {
        if (busy)
            throw FakeError("org.gtk.GDBus.UnmappedGError.Quark._r_2dinstaller_2derror_2dquark.Code1",
                            "busy");
        log.push_back("mark " + a.at(0).get<std::string>() + " " + a.at(1).get<std::string>());
        return {"rootfs.0", "marked"};
    });
    fake.method(installer, "GetPrimary", "s",
                [this](const std::string&, const json&) -> json { return json::array({primary}); });
    fake.method(installer, "InstallBundle", "", [this, installer](const std::string&, const json& a) -> json {
        log.push_back("install " + a.at(0).get<std::string>());
        if (!refuses.empty())
            throw FakeError("org.gtk.GDBus.UnmappedGError.Quark._g_2dio_2derror_2dquark.Code0", refuses);
        auto& loop = fake.bus().loop();
        for (const int percent : {20, 60, 99})
            loop.after(Millis(percent), [this, installer, percent] {
                fake.put("/", installer,
                         {{"Progress", variant("(isi)", json::array({percent, "Copying", 1}))}});
            });
        if (!silent)
            loop.after(Millis(120), [this, installer] {
                fake.put("/", installer, {{"LastError", variant("s", error)}});
                fake.signal("/", installer, "Completed", "i", json::array({result}));
            });
        return json::array();
    });
}

// ---- GitHub

FakeServer::FakeServer() {
    listen_ = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    sockaddr_in here{};
    here.sin_family = AF_INET;
    here.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t size = sizeof here;
    if (bind(listen_, reinterpret_cast<sockaddr*>(&here), size) || listen(listen_, 8) ||
        getsockname(listen_, reinterpret_cast<sockaddr*>(&here), &size))
        throw std::runtime_error("no server");
    port_ = ntohs(here.sin_port);
    thread_ = std::thread([this] { run(); });
}

FakeServer::~FakeServer() {
    stop_ = true;
    shutdown(listen_, SHUT_RDWR);
    thread_.join();
    close(listen_);
}

void FakeServer::set(const std::string& path, Page page) {
    const std::lock_guard lock(mutex_);
    pages_[path] = std::move(page);
}

std::vector<std::string> FakeServer::requests() {
    const std::lock_guard lock(mutex_);
    return requests_;
}

void FakeServer::run() {
    while (!stop_) {
        const int fd = accept4(listen_, nullptr, nullptr, SOCK_CLOEXEC);
        if (fd < 0) return;
        serve(fd);
        close(fd);
    }
}

void FakeServer::serve(int fd) {
    std::string request;
    char buffer[4096];
    while (request.find("\r\n\r\n") == std::string::npos) {
        const ssize_t n = read(fd, buffer, sizeof buffer);
        if (n <= 0) return;
        request.append(buffer, size_t(n));
    }
    const size_t start = request.find(' ') + 1;
    const std::string path = request.substr(start, request.find(' ', start) - start);
    Page page{"", std::string::npos, 404};
    {
        const std::lock_guard lock(mutex_);
        requests_.push_back(request);
        if (pages_.contains(path)) page = pages_[path];
    }
    size_t from = 0;
    const size_t range = request.find("Range: bytes=");
    if (range != std::string::npos && page.status == 200)
        from = std::stoul(request.substr(range + 13)), page.status = 206;
    std::string body = page.text.substr(std::min(from, page.text.size()));
    std::string answer = "HTTP/1.1 " + std::to_string(page.status) +
                         " So\r\nConnection: close\r\nContent-Length: " + std::to_string(body.size()) +
                         "\r\n";
    if (page.status == 206)
        answer += "Content-Range: bytes " + std::to_string(from) + "-" +
                  std::to_string(page.text.size() - 1) + "/" + std::to_string(page.text.size()) + "\r\n";
    if (page.stop_after != std::string::npos) body.resize(std::min(page.stop_after, body.size()));
    answer += "\r\n" + body;
    for (size_t at = 0; at < answer.size();) {
        const ssize_t n = send(fd, answer.data() + at, answer.size() - at, MSG_NOSIGNAL);
        if (n <= 0) return;
        at += size_t(n);
    }
}
}  // namespace ox::system
