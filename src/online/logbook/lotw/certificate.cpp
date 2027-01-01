#include "certificate.hpp"

#include <openssl/bio.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/objects.h>
#include <openssl/pem.h>
#include <openssl/pkcs12.h>
#include <openssl/provider.h>
#include <openssl/x509v3.h>

#include <algorithm>
#include <ctime>

#include "../../hostile.hpp"
#include "common/base64.hpp"
#include "common/bus.hpp"

namespace ox::online::logbook {
namespace {
// LoTW's own fields in a certificate.
constexpr char call_oid[] = "1.3.6.1.4.1.12348.1.1", from_oid[] = "1.3.6.1.4.1.12348.1.2",
               until_oid[] = "1.3.6.1.4.1.12348.1.3", dxcc_oid[] = "1.3.6.1.4.1.12348.1.4";

using Bio = std::unique_ptr<BIO, decltype(&BIO_free)>;
Bio reading(const std::string& bytes) {
    return {BIO_new_mem_buf(bytes.data(), static_cast<int>(bytes.size())), &BIO_free};
}
std::string written(BIO* bio) {
    char* data = nullptr;
    const long n = BIO_get_mem_data(bio, &data);
    return n > 0 ? std::string(data, static_cast<size_t>(n)) : "";
}

std::string text_in(const ASN1_STRING* s) {
    if (!s) return "";
    return {reinterpret_cast<const char*>(ASN1_STRING_get0_data(s)),
            static_cast<size_t>(ASN1_STRING_length(s))};
}

std::string subject_field(X509* x, const char* oid) {
    const std::unique_ptr<ASN1_OBJECT, decltype(&ASN1_OBJECT_free)> name(OBJ_txt2obj(oid, 1),
                                                                         &ASN1_OBJECT_free);
    const X509_NAME* subject = X509_get_subject_name(x);
    const int at = X509_NAME_get_index_by_OBJ(subject, name.get(), -1);
    return at < 0 ? "" : text_in(X509_NAME_ENTRY_get_data(X509_NAME_get_entry(subject, at)));
}

std::string extension(X509* x, const char* oid) {
    const std::unique_ptr<ASN1_OBJECT, decltype(&ASN1_OBJECT_free)> name(OBJ_txt2obj(oid, 1),
                                                                         &ASN1_OBJECT_free);
    const int at = X509_get_ext_by_OBJ(x, name.get(), -1);
    return at < 0 ? "" : text_in(X509_EXTENSION_get_data(X509_get_ext(x, at)));
}

// "2000-01-01" as ADIF writes it. otherwise: when it's missing, or nonsense.
std::string day(std::string text, const char* otherwise) {
    text.erase(std::remove(text.begin(), text.end(), '-'), text.end());
    const bool right = text.size() == 8 && text.find_first_not_of("0123456789") == std::string::npos;
    return right ? text : otherwise;
}

// In lines of 64 letters, each with its end.
std::string base64_lines(const std::string& bytes) {
    const std::string all = ox::base64(bytes);
    std::string lines;
    for (size_t i = 0; i < all.size(); i += 64) lines += all.substr(i, 64) + "\n";
    return lines;
}

struct Opened {
    EVP_PKEY* key = nullptr;
    X509* x = nullptr;
};

// Files that are some years old are locked in a way that OpenSSL only still opens with its "legacy" part.
// That has a place of its own here, so that nothing else can ever use it.
Opened open_p12(const std::string& file, const std::string& password) {
    const std::unique_ptr<OSSL_LIB_CTX, decltype(&OSSL_LIB_CTX_free)> place(OSSL_LIB_CTX_new(),
                                                                            &OSSL_LIB_CTX_free);
    OSSL_PROVIDER* today = OSSL_PROVIDER_load(place.get(), "default");
    OSSL_PROVIDER* old = OSSL_PROVIDER_load(place.get(), "legacy");
    PKCS12* p12 = PKCS12_init_ex(NID_pkcs7_data, place.get(), nullptr);
    Opened opened;
    const Bio in = reading(file);
    const bool is_one = d2i_PKCS12_bio(in.get(), &p12) != nullptr;
    const bool opens = is_one && PKCS12_parse(p12, password.c_str(), &opened.key, &opened.x, nullptr) == 1;
    PKCS12_free(p12);

    // The key is written out and read again, as it belongs to the place that goes now.
    std::string key;
    if (opens && opened.key) {
        const Bio out(BIO_new(BIO_s_mem()), &BIO_free);
        PEM_write_bio_PKCS8PrivateKey(out.get(), opened.key, nullptr, nullptr, 0, nullptr, nullptr);
        key = written(out.get());
    }
    EVP_PKEY_free(opened.key);
    opened.key =
        key.empty() ? nullptr : PEM_read_bio_PrivateKey(reading(key).get(), nullptr, nullptr, nullptr);
    OPENSSL_cleanse(key.data(), key.size());
    OSSL_PROVIDER_unload(old);
    OSSL_PROVIDER_unload(today);
    ERR_clear_error();
    if (!is_one) throw Refused("That isn't a certificate file. It ends in .p12.");
    if (!opens) {
        X509_free(opened.x);
        EVP_PKEY_free(opened.key);
        throw Refused("That isn't the password of this file.");
    }
    return opened;
}
}  // namespace

Certificate::Certificate(std::shared_ptr<X509> x, std::shared_ptr<EVP_PKEY> key)
    : x_(std::move(x)),
      key_(std::move(key)),
      call_(subject_field(x_.get(), call_oid)),
      dxcc_(extension(x_.get(), dxcc_oid)),
      from_(day(extension(x_.get(), from_oid), "00000000")),
      until_(day(extension(x_.get(), until_oid), "99999999")) {
    tm end{};
    if (ASN1_TIME_to_tm(X509_get0_notAfter(x_.get()), &end)) ends_ = static_cast<double>(timegm(&end));
}

Certificate Certificate::from_p12(const std::string& file, const std::string& password) {
    const Opened opened = open_p12(file, password);
    if (!opened.key || !opened.x) {
        X509_free(opened.x);
        EVP_PKEY_free(opened.key);
        throw Refused("There's no callsign certificate in that file.");
    }
    const Certificate c({opened.x, &X509_free}, {opened.key, &EVP_PKEY_free});
    // Through what is kept, so that it's good after the next start as well.
    if (const auto kept = from_kept(c.kept())) return *kept;
    throw Refused("There's no callsign certificate in that file.");
}

std::optional<Certificate> Certificate::from_kept(const std::string& text) {
    const std::string pem = from_base64(text).value_or("");
    const auto no_password = [](char*, int, int, void*) { return -1; };
    const std::shared_ptr<X509> x(PEM_read_bio_X509(reading(pem).get(), nullptr, no_password, nullptr),
                                  &X509_free);
    const std::shared_ptr<EVP_PKEY> key(
        PEM_read_bio_PrivateKey(reading(pem).get(), nullptr, no_password, nullptr), &EVP_PKEY_free);
    const bool belong = x && key && X509_check_private_key(x.get(), key.get()) == 1;
    ERR_clear_error();
    // LoTW knows RSA only.
    if (!belong || EVP_PKEY_get_base_id(key.get()) != EVP_PKEY_RSA) return {};
    Certificate c(x, key);
    const bool country = !c.dxcc_.empty() && c.dxcc_.size() <= 4 &&
                         c.dxcc_.find_first_not_of("0123456789") == std::string::npos;
    if (!is_callsign(c.call_) || !country) return {};
    return c;
}

std::string Certificate::kept() const {
    const Bio out(BIO_new(BIO_s_mem()), &BIO_free);
    PEM_write_bio_X509(out.get(), x_.get());
    PEM_write_bio_PKCS8PrivateKey(out.get(), key_.get(), nullptr, nullptr, 0, nullptr, nullptr);
    return ox::base64(written(out.get()));
}

std::string Certificate::base64() const {
    unsigned char* der = nullptr;
    const int n = i2d_X509(x_.get(), &der);
    const std::string bytes = n > 0 ? std::string(reinterpret_cast<char*>(der), static_cast<size_t>(n)) : "";
    OPENSSL_free(der);
    return base64_lines(bytes);
}

// RSA over SHA-1, which is what LoTW checks.
std::string Certificate::sign(const std::string& text) const {
    std::string out(static_cast<size_t>(EVP_PKEY_get_size(key_.get())), 0);
    size_t n = out.size();
    const std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> c(EVP_MD_CTX_new(), &EVP_MD_CTX_free);
    if (EVP_DigestSignInit(c.get(), nullptr, EVP_sha1(), nullptr, key_.get()) != 1 ||
        EVP_DigestSign(c.get(), reinterpret_cast<unsigned char*>(out.data()), &n,
                       reinterpret_cast<const unsigned char*>(text.data()), text.size()) != 1)
        throw std::runtime_error("signing for LoTW failed");
    out.resize(n);
    return base64_lines(out);
}
}  // namespace ox::online::logbook
