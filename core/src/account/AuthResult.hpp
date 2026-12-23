#pragma once
#include <utility>

#include "Account.hpp"

namespace core {
class AuthResult {
public:
    AuthResult(std::shared_ptr<Account> account, std::string msaResult) : _account(std::move(account)), _msaResult(std::move(msaResult)) {}

    std::shared_ptr<Account> getAccount() const { return _account; }
    std::string getMSAResult() const { return _msaResult; }
    bool hasFailed() const { return !_msaResult.empty(); }
    bool hasFailedOffline() const { return _msaResult == "offline"; }
    bool hasFailedTempUnavailability() const { return _msaResult == "temporarily_unavailable"; }

private:
    std::shared_ptr<Account> _account;
    std::string _msaResult;
};
} // namespace core
