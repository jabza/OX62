#include "update.hpp"

#include <curl/curl.h>
#include <fcntl.h>
#include <openssl/bio.h>
#include <openssl/cms.h>
#include <openssl/err.h>
#include <openssl/x509_vfy.h>
#include <unistd.h>

#include <cstdio>
#include <filesystem>
#include <memory>

#include "common/log.hpp"
#include "lists.hpp"

namespace fs = std::filesystem;

namespace ox::stations {
namespace {
constexpr curl_off_t biggest = 20'000'000;  // the list has 2.5 MB

constexpr char no_internet[] = "There's no internet. Join a Wi-Fi network in Settings, Connect.";
constexpr char not_there[] = "There are no new station lists to download. Try again later.";
constexpr char broke_off[] = "The download stopped halfway. Try again.";
constexpr char not_saved[] = "The station lists couldn't be saved. The card may be full.";
constexpr char not_signed[] = "What was downloaded isn't from OX62, so it wasn't used.";
constexpr char damaged[] = "What was downloaded is damaged, so it wasn't used. Try again.";
constexpr char too_new[] = "The new station lists need a newer OX62. Update OX62 first.";

template <auto fn>
struct Free {
    template <class T>
    void operator()(T* p) const {
        fn(p);
    }
};
using File = std::unique_ptr<std::FILE, Free<std::fclose>>;
using Curl = std::unique_ptr<CURL, Free<curl_easy_cleanup>>;
using Bio = std::unique_ptr<BIO, Free<BIO_free>>;
using Cms = std::unique_ptr<CMS_ContentInfo, Free<CMS_ContentInfo_free>>;
using Store = std::unique_ptr<X509_STORE, Free<X509_STORE_free>>;

struct Transfer {
    std::FILE* to;
    curl_off_t written = 0;
    const std::function<bool(int)>& progress;
};

size_t on_data(char* data, size_t one, size_t n, void* user) {
    auto& t = *static_cast<Transfer*>(user);
    t.written += static_cast<curl_off_t>(n);
    return t.written > biggest ? 0 : std::fwrite(data, one, n, t.to);
}

int on_progress(void* user, curl_off_t total, curl_off_t now, curl_off_t, curl_off_t) {
    return static_cast<Transfer*>(user)->progress(total > 0 ? static_cast<int>(now * 100 / total) : 0) ? 0
                                                                                                       : 1;
}

const char* sentence_for(CURLcode code) {
    switch (code) {
        case CURLE_COULDNT_RESOLVE_HOST:
        case CURLE_COULDNT_RESOLVE_PROXY:
        case CURLE_COULDNT_CONNECT:
            return no_internet;
        case CURLE_HTTP_RETURNED_ERROR:
        case CURLE_FILE_COULDNT_READ_FILE:
            return not_there;
        default:
            return broke_off;
    }
}

void fetch(const std::string& address, const std::string& to, const std::function<bool(int)>& progress) {
    const File file(std::fopen(to.c_str(), "wb"));
    if (!file) throw UpdateFailed(not_saved);
    const Curl curl(curl_easy_init());
    Transfer transfer{file.get(), 0, progress};
    CURL* c = curl.get();
    curl_easy_setopt(c, CURLOPT_URL, address.c_str());
    // GitHub sends it on to another address, but https never leads to anything else.
    const std::string only = address.substr(0, address.find(':'));
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, only.c_str());
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 20L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 100L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 30L);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "OX62");
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, on_data);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &transfer);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, on_progress);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, &transfer);
    if (const CURLcode r = curl_easy_perform(c); r != CURLE_OK) {
        log_warning(address + ": " + curl_easy_strerror(r));
        throw UpdateFailed(r == CURLE_WRITE_ERROR && transfer.written <= biggest ? not_saved
                                                                                 : sentence_for(r));
    }
    if (std::fflush(file.get()) != 0 || fsync(fileno(file.get())) != 0) throw UpdateFailed(not_saved);
}

// Takes the files of an update away again, however it ends.
struct Cleaner {
    std::string file, signature;
    ~Cleaner() {
        std::error_code ignored;
        fs::remove(file, ignored);
        fs::remove(signature, ignored);
    }
};

std::string date_of(const std::string& file) {
    try {
        return open_list(file).made;
    } catch (const OtherFormat&) {
        throw UpdateFailed(too_new);
    } catch (const BadFile& e) {
        log_warning(e.what());
        throw UpdateFailed(damaged);
    }
}

void put_in_place(const std::string& from, const std::string& to) {
    std::error_code error;
    fs::rename(from, to, error);
    if (error) throw UpdateFailed(not_saved);
    // The name has to reach the card too.
    const int folder = open(fs::path(to).parent_path().c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (folder >= 0) {
        fsync(folder);
        close(folder);
    }
}
}  // namespace

bool is_signed(const std::string& file, const std::string& signature, const std::string& keyring) {
    const Bio data(BIO_new_file(file.c_str(), "rb")), sig(BIO_new_file(signature.c_str(), "rb"));
    const Store store(X509_STORE_new());
    bool ok = data && sig && store && X509_STORE_load_file(store.get(), keyring.c_str()) == 1;
    if (ok) {
        // The radio's clock can be years out, and a certificate that is ours stays ours.
        X509_STORE_set_flags(store.get(), X509_V_FLAG_NO_CHECK_TIME);
        X509_STORE_set_purpose(store.get(), X509_PURPOSE_ANY);
        const Cms cms(d2i_CMS_bio(sig.get(), nullptr));
        ok = cms && CMS_is_detached(cms.get()) == 1 &&
             CMS_verify(cms.get(), nullptr, store.get(), data.get(), nullptr, CMS_BINARY) == 1;
    }
    ERR_clear_error();
    return ok;
}

bool update_list(const Download& what, const std::function<bool(int)>& progress) {
    const std::string file = what.file + ".new", signature = file + ".sig";
    std::error_code ignored;
    fs::create_directories(fs::path(what.file).parent_path(), ignored);
    const Cleaner cleaner{file, signature};
    // The signature first: it is small, so if there is none or no internet, that is known at once.
    fetch(what.address + ".sig", signature, [&](int) { return progress(0); });
    fetch(what.address, file, progress);
    if (!is_signed(file, signature, what.keyring)) throw UpdateFailed(not_signed);
    if (date_of(file) <= what.have) return false;
    put_in_place(file, what.file);
    return true;
}

Updater::Updater(Loop& loop) : loop_(loop) {
    curl_global_init(CURL_GLOBAL_DEFAULT);
}

Updater::~Updater() {
    stop_ = true;
    if (thread_.joinable()) thread_.join();
}

void Updater::start(const Download& what, std::function<void(int)> progress,
                    std::function<void(bool, const std::string&)> done) {
    if (running_) return;
    if (thread_.joinable()) thread_.join();
    running_ = true;
    const std::weak_ptr<bool> alive = alive_;
    const auto on_loop = [this, alive](std::function<void()> fn) {
        loop_.post([alive, fn = std::move(fn)] {
            if (alive.lock()) fn();
        });
    };
    thread_ = std::thread([this, what, progress = std::move(progress), done = std::move(done), on_loop] {
        bool newer = false;
        std::string error;
        int last = -1;
        try {
            newer = update_list(what, [&](int percent) {
                if (percent != last) on_loop([progress, percent] { progress(percent); });
                last = percent;
                return !stop_;
            });
        } catch (const UpdateFailed& e) {
            error = e.what();
        } catch (const std::exception& e) {
            log_error(e.what());
            error = damaged;
        }
        on_loop([this, done, newer, error] {
            running_ = false;
            done(newer, error);
        });
    });
}
}  // namespace ox::stations
