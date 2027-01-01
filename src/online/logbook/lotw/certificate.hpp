#pragma once
// A LoTW certificate with its key: whose callsign it is, which contacts it's good for, and signing with it.
// The ARRL gives it to a person as a .p12 file, with TrustedQSL.
#include <memory>
#include <optional>
#include <string>

typedef struct evp_pkey_st EVP_PKEY;
typedef struct x509_st X509;

namespace ox::online::logbook {
class Certificate {
public:
    // Refused when it isn't such a file, or has another password.
    static Certificate from_p12(const std::string& file, const std::string& password);
    // As it's kept by Settings, in one line. Nothing when that isn't one.
    static std::optional<Certificate> from_kept(const std::string& text);
    std::string kept() const;

    const std::string& call() const { return call_; }
    const std::string& dxcc() const { return dxcc_; }  // ADIF's number of the country, "291"
    // The days a contact may be from, "20000101". LoTW gives out a new one after a while.
    const std::string& from() const { return from_; }
    const std::string& until() const { return until_; }
    double ends() const { return ends_; }  // UTC. After that LoTW takes nothing signed with it

    std::string base64() const;                       // the certificate alone, in lines of 64
    std::string sign(const std::string& text) const;  // in lines of 64, too

private:
    Certificate(std::shared_ptr<X509> x, std::shared_ptr<EVP_PKEY> key);

    std::shared_ptr<X509> x_;
    std::shared_ptr<EVP_PKEY> key_;
    std::string call_, dxcc_, from_, until_;
    double ends_ = 0;
};
}  // namespace ox::online::logbook
