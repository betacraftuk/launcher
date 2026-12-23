#pragma once

#include "Account.hpp"
#include "AuthResult.hpp"

#define DEMO_ACCOUNT_UUID "00000000-0000-0000-0000-000000000000"

namespace core {
class AccountList {
public:
    static void init() { init("accounts.json"); }
    static void init(const std::string &pathToList);
    static void update();

    static std::shared_ptr<Account> getSelected();
    static std::shared_ptr<Account> get(const std::string &uuid);
    static std::shared_ptr<Account> getOrSelected(const std::string &uuid);
    static std::vector<Account> list();

    static void add(const Account &account);
    static void remove(const std::string &uuid);
    static void update(const Account &account);
    static std::shared_ptr<AuthResult> refresh(const std::string &uuid);
    static void select(const std::string &uuid);

    static void registerSensitiveData();
    static void registerSensitiveData(const Account &account, bool uuid);

    static std::vector<std::string> forbidden_access_tokens;
    static std::vector<std::string> forbidden_profile_ids;

private:
    static std::string selected;
    static std::vector<Account> accounts;
};
} // namespace core
